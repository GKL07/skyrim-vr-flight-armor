#include "FlightEffects.h"

#include "Config.h"
#include "FlightAudio.h"

#include <RE/B/BGSExplosion.h>
#include <RE/B/BGSProjectile.h>
#include <RE/B/BSTempEffectParticle.h>
#include <RE/B/bhkCharProxyController.h>
#include <RE/B/bhkWorld.h>
#include <RE/H/hkpCharacterProxy.h>
#include <RE/H/hkpRootCdPoint.h>
#include <RE/H/hkpShapePhantom.h>
#include <RE/H/hkpWorld.h>
#include <RE/H/hkpWorldRayCastInput.h>
#include <RE/H/hkpWorldRayCastOutput.h>
#include <RE/T/TESHavokUtilities.h>

namespace FlightArmor
{
	namespace
	{
		constexpr float kBlastRadius = 320.0f;
		RE::BGSExplosion* flightExplosion{};

		const RE::BGSExplosion* GetExplosionSource(RE::TESDataHandler& a_data)
		{
			// Resolve the installed spell's visual, including mesh replacers.
			if (auto* spell = a_data.LookupForm<RE::SpellItem>(0x12FD0, "Skyrim.esm")) {
				for (const auto* effect : spell->effects) {
					if (!effect || !effect->baseEffect) {
						continue;
					}
					const auto& magic = effect->baseEffect->data;
					const auto* projectile = magic.projectileBase;
					auto* source = projectile ? projectile->data.explosionType : nullptr;
					for (const auto* candidate : { source, magic.explosion }) {
						if (candidate && candidate->GetModel() && *candidate->GetModel()) {
							return candidate;
						}
					}
				}
			}
			// Spell overhauls may replace the projectile or remove its explosion.
			for (const auto* candidate : a_data.GetFormArray<RE::BGSExplosion>()) {
				if (candidate && candidate->GetFormID() < 0x01000000 && candidate->GetModel()) {
					std::string path{ candidate->GetModel() };
					std::transform(path.begin(), path.end(), path.begin(), [](unsigned char c) {
						return static_cast<char>(std::tolower(c));
					});
					if (path.find("fireball") != std::string::npos) {
						return candidate;
					}
				}
			}
			return nullptr;
		}

		// Public SKSE messaging ABI of Dismembering Framework API 1.0.2.
		// https://github.com/Seb263/SkyrimSE_DismemberingFramework/blob/master/src/API.h
		constexpr std::uint32_t kDismemberRequest = 0x46440000;
		constexpr std::size_t kDismemberVersion = 0x010002;

		struct DismembermentParams
		{
			bool forceExecution{ true };  // A flight impact is neither a weapon swing nor a vanilla killmove.
			std::string specificNode{};
			bool ignoreArmorClass{};
			bool noLimbImpulse{};
			bool noSoundEffect{};
			bool noPlayerEffect{ true };
			RE::HitData* hitData{};
		};

		class DismemberingAPI
		{
		public:
			virtual std::size_t GetVersion() const = 0;
			virtual void Dismember(
				RE::Actor*, const RE::BSFixedString&, RE::Actor*, RE::TESObjectWEAP*, const DismembermentParams*) const = 0;
		};

		const DismemberingAPI* dismembering{};

		struct Impact
		{
			RE::NiPoint3 position;
			RE::NiPoint3 normal;
			RE::ActorHandle target;
		};

		RE::NiPoint3 FromHavok(const RE::hkVector4& a_vector)
		{
			alignas(16) float components[4]{};
			_mm_store_ps(components, a_vector.quad);
			return { components[0], components[1], components[2] };
		}

		bool IsSolidSurface(RE::COL_LAYER a_layer)
		{
			switch (a_layer) {
			case RE::COL_LAYER::kStatic:
			case RE::COL_LAYER::kAnimStatic:
			case RE::COL_LAYER::kTerrain:
			case RE::COL_LAYER::kTrees:
			case RE::COL_LAYER::kGround:
			case RE::COL_LAYER::kTransparent:
			case RE::COL_LAYER::kCollisionBox:
			case RE::COL_LAYER::kInvisibleWall:
				return true;
			default:
				return false;
			}
		}

		std::optional<Impact> MakeImpact(
			RE::PlayerCharacter& a_player, const RE::hkpCollidable& a_hit, const RE::NiPoint3& a_position,
			const RE::NiPoint3& a_normal, const RE::NiPoint3& a_direction)
		{
			if (a_normal.Dot(a_direction) >= -0.57f) {
				return std::nullopt;
			}
			const auto layer = a_hit.GetCollisionLayer();
			const bool actorLayer = layer == RE::COL_LAYER::kBiped || layer == RE::COL_LAYER::kCharController ||
			                        layer == RE::COL_LAYER::kBipedNoCC;
			RE::ActorHandle actorHandle;
			if (actorLayer) {
				auto* ref = RE::TESHavokUtilities::FindCollidableRef(a_hit);
				auto* actor = ref ? ref->As<RE::Actor>() : nullptr;
				if (!actor || actor == &a_player || actor->IsDead()) {
					return std::nullopt;
				}
				actorHandle = actor->GetHandle();
			} else if (!IsSolidSurface(layer) || a_normal.z < -0.75f ||
			           (a_normal.z > 0.75f && a_direction.z > -0.55f)) {
				// A dive can strike a floor. Horizontal travel over uneven ground cannot.
				return std::nullopt;
			}

			return Impact{ a_position, a_normal, actorHandle };
		}

		std::optional<Impact> FindImpact(
			RE::PlayerCharacter& a_player, RE::bhkCharacterController& a_controller, const RE::NiPoint3& a_position,
			const RE::NiPoint3& a_direction, float a_worldScale, bool a_testRays)
		{
			auto* world = a_controller.GetHavokWorld();
			if (!world) {
				return std::nullopt;
			}
			RE::BSReadLockGuard lock(world->worldLock);

			// Inspect the capsule contacts the VR controller actually used to resolve motion.
			auto* proxyController = skyrim_cast<RE::bhkCharProxyController*>(&a_controller);
			auto* proxy = proxyController ? proxyController->GetCharacterProxy() : nullptr;
			if (proxy && proxy->shapePhantom) {
				const auto* self = proxy->shapePhantom->GetCollidable();
				for (const auto& point : proxy->manifold) {
					const bool selfIsA = point.rootCollidableA == self;
					const auto* other = selfIsA ? point.rootCollidableB : point.rootCollidableA;
					if (!other || (!selfIsA && point.rootCollidableB != self)) {
						continue;
					}
					const auto up = FromHavok(point.contact.separatingNormal);
					const auto normal = selfIsA ? up : -up;
					const auto position = FromHavok(point.contact.position) / a_worldScale;
					if ((position - a_position).SqrLength() <= 150.0f * 150.0f) {
						if (auto impact = MakeImpact(a_player, *other, position, normal, a_direction)) {
							return impact;
						}
					}
				}
			}

			auto* havok = a_testRays ? world->GetWorld1() : nullptr;
			if (!havok) {
				return std::nullopt;
			}

			// A short fallback probe covers controllers without a contact manifold.
			const float reach = std::clamp(a_controller.radius / a_worldScale + 8.0f, 27.0f, 42.0f);
			for (const float height : { 10.0f, 64.0f, 35.0f, 92.0f }) {
				// Controller position is at the feet. Only probe below the feet
				// during a steep descent that lost forward velocity.
				const bool downward = height == 10.0f;
				if (downward && a_direction.z > -0.55f) {
					continue;
				}
				const auto start = a_position + RE::NiPoint3{ 0.0f, 0.0f, height };
				const auto end = downward ? a_position - RE::NiPoint3{ 0.0f, 0.0f, 12.0f } :
				                            start + a_direction * reach;
				RE::hkpWorldRayCastInput input{};
				input.from = RE::hkVector4(start * a_worldScale);
				input.to = RE::hkVector4(end * a_worldScale);
				input.filterInfo.SetCollisionLayer(RE::COL_LAYER::kSpell);
				input.enableShapeCollectionFilter = true;
				RE::hkpWorldRayCastOutput hit{};
				havok->CastRay(input, hit);
				if (hit.HasHit() && hit.hitFraction >= 0.0f && hit.hitFraction < 1.0f) {
					if (auto impact = MakeImpact(a_player, *hit.rootCollidable,
							start + (end - start) * hit.hitFraction, FromHavok(hit.normal), a_direction)) {
						return impact;
					}
				}
			}
			return std::nullopt;
		}

		bool CanDamage(RE::Actor& a_target, const RE::PlayerCharacter& a_player)
		{
			return &a_target != &a_player && a_target.Is3DLoaded() && !a_target.IsDead() && !a_target.IsGhost() &&
			       !a_target.IsEssential() && !a_target.IsProtected() && !a_target.IsPlayerTeammate();
		}

		void DamageActor(
			RE::Actor& a_target, RE::PlayerCharacter& a_player, const RE::NiPoint3& a_position,
			const RE::NiPoint3& a_direction, float a_damage, bool a_direct)
		{
			auto* values = a_target.AsActorValueOwner();
			if (!values) {
				return;
			}
			// Apply positive health damage with normal difficulty scaling and
			// player attribution. Only pass confirmed health loss to the framework.
			const float before = values->GetActorValue(RE::ActorValue::kHealth);
			const bool result = a_target.DoDamage(a_damage, &a_player, false);
			const float after = values->GetActorValue(RE::ActorValue::kHealth);
			const bool fatal = a_target.IsDead() || after <= 0.0f;
			logger::info("Flight damage target={:08X} direct={} requested={:.1f} health={:.1f}->{:.1f} result={} fatal={}",
				a_target.GetFormID(), a_direct, a_damage, before, after, result, fatal);
			if (after >= before || !dismembering || (!a_direct && !fatal)) {
				return;
			}

			RE::HitData hit{};
			hit.target = a_target.GetHandle();
			hit.aggressor = a_player.GetHandle();
			hit.hitPosition = a_position;
			hit.hitDirection = a_direction;
			hit.totalDamage = before - after;
			hit.physicalDamage = hit.totalDamage;
			hit.flags.set(RE::HitData::Flag::kExplosion);
			if (fatal) {
				hit.flags.set(RE::HitData::Flag::kFatal);
			}
			DismembermentParams params;
			params.hitData = &hit;
			const RE::BSFixedString nearestNode{};
			dismembering->Dismember(&a_target, nearestNode, &a_player, nullptr, &params);
		}

		void SpawnExplosion(RE::PlayerCharacter& a_player, const Impact& a_impact)
		{
			auto* data = RE::TESDataHandler::GetSingleton();
			if (!data || !flightExplosion || !Config::Get().speedVisuals) {
				return;
			}
			const auto position = a_impact.position + a_impact.normal * 6.0f;
			auto* cell = a_player.GetParentCell();
			// Use the same non-persistent placement path as PlaceObjectAtMe, but
			// place the explosion at the contact instead of the player's feet.
			const auto handle = data->CreateReferenceAtLocation(flightExplosion, position, RE::NiPoint3{},
				cell, a_player.GetWorldspace(), nullptr, nullptr, RE::ObjectRefHandle{}, false, true);
			if (handle) {
				logger::info("Flight impact placed native explosion.");
			} else {
				const auto* particle = RE::BSTempEffectParticle::Spawn(cell, 1.6f, flightExplosion->GetModel(),
					RE::NiMatrix3{}, position, 1.0f, 0, nullptr);
				logger::info("Flight explosion returned no handle. Particle fallback={}.", particle != nullptr);
			}
		}

		void QueueImpact(
			RE::PlayerCharacter& a_player, const Impact& a_impact, float a_power, const RE::NiPoint3& a_direction)
		{
			auto* tasks = SKSE::GetTaskInterface();
			if (!tasks) {
				return;
			}
			const auto cell = a_player.GetParentCell()->GetFormID();
			tasks->AddTask([cell, impact = a_impact, a_power, a_direction]() {
				auto* player = RE::PlayerCharacter::GetSingleton();
				auto* world = RE::TES::GetSingleton();
				if (!player || !world || !player->GetParentCell() || player->GetParentCell()->GetFormID() != cell ||
				    (player->GetPosition() - impact.position).SqrLength() > 480.0f * 480.0f) {
					return;
				}

				SpawnExplosion(*player, impact);
				const auto directTarget = impact.target.get();
				if (directTarget && CanDamage(*directTarget, *player)) {
					DamageActor(*directTarget, *player, impact.position, a_direction, 140.0f * a_power, true);
				} else if (impact.target) {
					logger::info("Flight direct target unavailable or exempt from impact damage.");
				}

				// Collect handles before damage or dismemberment can modify the active references.
				std::array<RE::ActorHandle, 16> nearby{};
				std::size_t count = 0;
				world->ForEachReferenceInRange(player, kBlastRadius + 112.0f, [&](RE::TESObjectREFR* a_ref) {
					auto* actor = a_ref ? a_ref->As<RE::Actor>() : nullptr;
					if (actor && actor != directTarget.get() && CanDamage(*actor, *player) && actor->IsHostileToActor(player)) {
						const auto center = actor->GetPosition() + RE::NiPoint3{ 0.0f, 0.0f, 58.0f };
						bool losResult = false;
						if ((center - impact.position).SqrLength() < kBlastRadius * kBlastRadius &&
						    player->HasLineOfSight(actor, losResult)) {
							nearby[count++] = actor->GetHandle();
							if (count == nearby.size()) {
								return RE::BSContainer::ForEachResult::kStop;
							}
						}
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
				logger::info("Flight blast eligible nearby hostiles={}.", count);
				for (std::size_t i = 0; i < count; ++i) {
					if (const auto actor = nearby[i].get(); actor && CanDamage(*actor, *player)) {
						const auto center = actor->GetPosition() + RE::NiPoint3{ 0.0f, 0.0f, 58.0f };
						const auto offset = center - impact.position;
						const float distance = offset.Length();
						if (distance < kBlastRadius) {
							const float damage = 95.0f * a_power * (1.0f - distance / kBlastRadius);
							const auto direction = distance > 0.01f ? offset / distance : a_direction;
							DamageActor(*actor, *player, center, direction, damage, false);
						}
					}
				}
			});
		}
	}

	void FlightEffects::InitializeExplosion(RE::TESDataHandler& a_data, std::string_view a_plugin)
	{
		auto* visual = a_data.LookupForm<RE::BGSExplosion>(0x808, a_plugin);
		const auto* source = GetExplosionSource(a_data);
		if (!visual || !source) {
			logger::warn("Flight explosion unavailable (template={}, Fireball visual={}).",
				visual != nullptr, source != nullptr);
			return;
		}
		// Only modify our own EXPL. Do not copy the spell, damage, force, audio,
		// image-space effects or spawned projectiles from the source explosion.
		visual->SetModel(source->GetModel());
		visual->data.light = source->data.light;
		flightExplosion = visual;
		logger::info("Flight impact explosion ready (source={:08X}, model='{}').",
			source->GetFormID(), visual->GetModel());
	}

	void FlightEffects::ConnectDismemberingFramework()
	{
		if (dismembering || !Config::Get().impactDamage) {
			return;
		}
		if (const auto* messaging = SKSE::GetMessagingInterface()) {
			const DismemberingAPI* api = nullptr;
			messaging->Dispatch(kDismemberRequest, &api, sizeof(api), "DismemberingFramework");
			if (api && api->GetVersion() == kDismemberVersion) {
				dismembering = api;
				logger::info("Dismembering Framework API connected for x5 impacts.");
			} else if (api) {
				logger::warn("Dismembering Framework API version unsupported. Flight impact damage remains active.");
			}
		}
	}

	void FlightEffects::ResetMotion()
	{
		previousCell_ = 0;
		recentVelocity_ = {};
		sampleTime_ = 0.0f;
	}

	void FlightEffects::Reset()
	{
		ResetMotion();
		impactLatched_ = false;
		impactCooldown_ = 0.0f;
		visuals_.Reset();
	}

	void FlightEffects::UpdateIdle(RE::PlayerCharacter& a_player, float a_dt)
	{
		ResetMotion();
		impactCooldown_ = std::max(0.0f, impactCooldown_ - a_dt);
		FlightAudio::UpdateWind(0.0f, a_dt);
		if (Config::Get().speedVisuals) {
			visuals_.Update(a_player, 0.0f, a_dt);
		}
	}

	void FlightEffects::PlaySonicBoom(RE::PlayerCharacter& a_player, const RE::NiPoint3& a_direction)
	{
		logger::info("Flight x5 sonic boost engaged.");
		const auto origin = a_player.GetPosition() + RE::NiPoint3{ 0.0f, 0.0f, 82.0f } - a_direction * 96.0f;
		FlightAudio::PlaySonicBoom(origin);
		if (Config::Get().speedVisuals) {
			visuals_.StartSonicBoom(origin, a_direction);
		}
	}

	void FlightEffects::Update(
		RE::PlayerCharacter& a_player, RE::bhkCharacterController& a_controller, const RE::NiPoint3& a_direction,
		float a_commandSpeed, float a_dt)
	{
		const auto& cfg = Config::Get();
		auto* cell = a_player.GetParentCell();
		impactCooldown_ = std::max(0.0f, impactCooldown_ - a_dt);

		if (cfg.impactDamage && cell) {
			const float worldScale = RE::bhkWorld::GetWorldScale();
			RE::hkVector4 physicsPosition;
			a_controller.GetPositionImpl(physicsPosition, true);
			const auto position = FromHavok(physicsPosition);
			const auto cellID = cell->GetFormID();
			const auto travel = position - physicsPosition_;

			if (previousCell_ != cellID || travel.SqrLength() > 3.5f * 3.5f) {
				// A load, teleport, or cell transition cannot count as an approach.
				ResetMotion();
				previousCell_ = cellID;
				physicsPosition_ = position;
			} else if (worldScale > 0.0f) {
				sampleTime_ = std::min(0.16f, sampleTime_ + a_dt);
				recentVelocity_ *= std::exp(-a_dt / 0.14f);
				float forwardSpeed = 0.0f;
				if (travel.SqrLength() > 0.000025f) {
					const auto velocity = travel / sampleTime_;
					forwardSpeed = velocity.Dot(a_direction);
					if (forwardSpeed > recentVelocity_.Dot(a_direction)) {
						recentVelocity_ = velocity;
					}
					physicsPosition_ = position;
					sampleTime_ = 0.0f;
				}

				const float approachSpeed = std::min(recentVelocity_.Dot(a_direction), a_commandSpeed * 1.35f);
				const float minImpactSpeed = std::max(9.0f, cfg.baseSpeed * 2.35f);
				const bool canImpact = approachSpeed >= minImpactSpeed && a_commandSpeed >= minImpactSpeed;
				const bool testRays = canImpact && forwardSpeed < approachSpeed * 0.78f;
				const auto impact = a_commandSpeed >= minImpactSpeed * 0.55f ?
				                        FindImpact(a_player, a_controller, position / worldScale, a_direction, worldScale, testRays) :
				                        std::nullopt;

				if (!impact && forwardSpeed > 3.0f) {
					impactLatched_ = false;
				}
				if (impact && canImpact && !impactLatched_ && impactCooldown_ <= 0.0f) {
					const float power = std::clamp(approachSpeed / (cfg.baseSpeed * 5.0f), 0.65f, 1.5f);
					impactLatched_ = true;
					impactCooldown_ = 0.85f;
					recentVelocity_ = {};
					logger::info("Flight x5 impact at {:.1f} m/s (NPC={}, normal Z={:.2f}).",
						approachSpeed, static_cast<bool>(impact->target), impact->normal.z);
					FlightAudio::PlayImpact(impact->position);
					if (cfg.speedVisuals) {
						visuals_.StartImpact(impact->position, impact->normal);
					}
					QueueImpact(a_player, *impact, power, a_direction);
				}
			}
		}

		// Drive wind from smoothed airspeed across the full cruise-to-sprint range.
		const float strength = !impactLatched_ && a_commandSpeed >= 1.0f ?
		                           std::clamp(a_commandSpeed / (cfg.baseSpeed * 5.0f), 0.0f, 1.6f) :
		                           0.0f;
		FlightAudio::UpdateWind(strength, a_dt);
		if (cfg.speedVisuals) {
			visuals_.Update(a_player, strength, a_dt);
		}
	}
}
