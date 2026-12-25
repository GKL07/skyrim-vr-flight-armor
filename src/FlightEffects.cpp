#include "FlightEffects.h"

#include "Config.h"
#include "FlightAudio.h"

#include <RE/B/BSTempEffectParticle.h>
#include <RE/B/bhkWorld.h>
#include <RE/H/hkpWorld.h>
#include <RE/H/hkpWorldRayCastInput.h>
#include <RE/H/hkpWorldRayCastOutput.h>
#include <RE/T/TESHavokUtilities.h>

namespace FlightArmor
{
	namespace
	{
		constexpr char kWindMesh[]{ "SkyrimVRFlightArmor/Wind.nif" };
		constexpr char kWaveMesh[]{ "SkyrimVRFlightArmor/Shockwave.nif" };
		constexpr std::uint32_t kWorldEffectFlags = 7;
		constexpr float kBlastRadius = 240.0f;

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

		RE::NiPoint3 GetNormal(const RE::hkVector4& a_normal)
		{
			alignas(16) float components[4]{};
			_mm_store_ps(components, a_normal.quad);
			return { components[0], components[1], components[2] };
		}

		RE::NiMatrix3 OrientEffect(const RE::NiPoint3& a_forward)
		{
			const RE::NiPoint3 up = std::abs(a_forward.z) > 0.95f ?
			                            RE::NiPoint3{ 0.0f, 1.0f, 0.0f } :
			                            RE::NiPoint3{ 0.0f, 0.0f, 1.0f };
			const auto right = a_forward.UnitCross(up);
			return RE::NiMatrix3{ right, a_forward, right.Cross(a_forward) }.Transpose();
		}

		void SpawnEffect(
			RE::TESObjectCELL& a_cell, const char* a_mesh, const RE::NiPoint3& a_position,
			const RE::NiPoint3& a_direction, float a_scale, float a_lifetime)
		{
			RE::BSTempEffectParticle::Spawn(
				&a_cell, a_lifetime, a_mesh, OrientEffect(a_direction), a_position, a_scale, kWorldEffectFlags, nullptr);
		}

		bool IsWall(RE::COL_LAYER a_layer)
		{
			switch (a_layer) {
			case RE::COL_LAYER::kStatic:
			case RE::COL_LAYER::kAnimStatic:
			case RE::COL_LAYER::kTerrain:
			case RE::COL_LAYER::kTrees:
			case RE::COL_LAYER::kGround:
			case RE::COL_LAYER::kTransparent:
			case RE::COL_LAYER::kInvisibleWall:
				return true;
			default:
				return false;
			}
		}

		std::optional<Impact> FindImpact(
			RE::PlayerCharacter& a_player, RE::bhkCharacterController& a_controller, const RE::NiPoint3& a_start,
			const RE::NiPoint3& a_end, const RE::NiPoint3& a_direction, float a_worldScale)
		{
			auto* world = a_controller.GetHavokWorld();
			if (!world) {
				return std::nullopt;
			}

			RE::BSReadLockGuard lock(world->worldLock);
			auto* havok = world->GetWorld1();
			if (!havok) {
				return std::nullopt;
			}

			const auto start = a_start * a_worldScale;
			const auto end = a_end * a_worldScale;
			RE::hkpWorldRayCastInput input{};
			input.from = { start.x, start.y, start.z, 0.0f };
			input.to = { end.x, end.y, end.z, 0.0f };
			input.filterInfo.SetCollisionLayer(RE::COL_LAYER::kSpell);
			input.enableShapeCollectionFilter = true;

			RE::hkpWorldRayCastOutput hit{};
			havok->CastRay(input, hit);
			if (!hit.HasHit() || hit.hitFraction < 0.0f || hit.hitFraction >= 1.0f) {
				return std::nullopt;
			}
			const auto normal = GetNormal(hit.normal);
			if (normal.Dot(a_direction) > -0.68f) {
				return std::nullopt;
			}

			const auto layer = hit.rootCollidable->GetCollisionLayer();
			const bool actorLayer = layer == RE::COL_LAYER::kBiped || layer == RE::COL_LAYER::kCharController ||
			                        layer == RE::COL_LAYER::kBipedNoCC;
			RE::ActorHandle actorHandle;
			if (actorLayer) {
				auto* ref = RE::TESHavokUtilities::FindCollidableRef(*hit.rootCollidable);
				auto* actor = ref ? ref->As<RE::Actor>() : nullptr;
				if (!actor || actor == &a_player || actor->IsDead()) {
					return std::nullopt;
				}
				actorHandle = actor->GetHandle();
			} else if (!IsWall(layer) || normal.z > 0.72f) {
				return std::nullopt;
			}

			return Impact{ a_start + (a_end - a_start) * hit.hitFraction, normal, actorHandle };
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
			a_target.HandleHealthDamage(&a_player, -a_damage);
			const bool fatal = a_target.IsDead();
			if (!dismembering || (!a_direct && !fatal)) {
				return;
			}

			RE::HitData hit{};
			hit.target = a_target.GetHandle();
			hit.aggressor = a_player.GetHandle();
			hit.hitPosition = a_position;
			hit.hitDirection = a_direction;
			hit.totalDamage = a_damage;
			hit.physicalDamage = a_damage;
			hit.flags.set(RE::HitData::Flag::kExplosion);
			if (fatal) {
				hit.flags.set(RE::HitData::Flag::kFatal);
			}
			DismembermentParams params;
			params.hitData = &hit;
			const RE::BSFixedString nearestNode{};
			dismembering->Dismember(&a_target, nearestNode, &a_player, nullptr, &params);
		}

		void QueueImpactDamage(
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

				const auto directTarget = impact.target.get();
				if (directTarget && CanDamage(*directTarget, *player)) {
					DamageActor(*directTarget, *player, impact.position, a_direction, 110.0f * a_power, true);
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
				for (std::size_t i = 0; i < count; ++i) {
					if (const auto actor = nearby[i].get(); actor && CanDamage(*actor, *player)) {
						const auto center = actor->GetPosition() + RE::NiPoint3{ 0.0f, 0.0f, 58.0f };
						const auto offset = center - impact.position;
						const float distance = offset.Length();
						if (distance < kBlastRadius) {
							const float damage = 56.0f * a_power * (1.0f - distance / kBlastRadius);
							const auto direction = distance > 0.01f ? offset / distance : a_direction;
							DamageActor(*actor, *player, center, direction, damage, false);
						}
					}
				}
			});
		}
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
		previousVelocity_ = {};
		windDelay_ = 0.0f;
	}

	void FlightEffects::PlaySonicBoom(RE::PlayerCharacter& a_player, const RE::NiPoint3& a_direction) const
	{
		FlightAudio::PlaySonicBoom();
		if (auto* cell = a_player.GetParentCell(); cell && Config::Get().speedVisuals) {
			const auto chest = a_player.GetPosition() + RE::NiPoint3{ 0.0f, 0.0f, 95.0f };
			SpawnEffect(*cell, kWaveMesh, chest + a_direction * 245.0f, a_direction, 1.35f, 0.42f);
		}
	}

	void FlightEffects::Update(
		RE::PlayerCharacter& a_player, RE::bhkCharacterController& a_controller, const RE::NiPoint3& a_direction,
		float a_commandSpeed, bool a_boosting, float a_dt)
	{
		const auto& cfg = Config::Get();
		auto* cell = a_player.GetParentCell();
		if (!cell || (!cfg.speedVisuals && !cfg.impactDamage)) {
			ResetMotion();
			return;
		}

		const auto position = a_player.GetPosition();
		const auto cellID = cell->GetFormID();
		const auto lastPosition = previousPosition_;
		const bool sameCell = previousCell_ == cellID;
		previousPosition_ = position;
		previousCell_ = cellID;
		impactCooldown_ = std::max(0.0f, impactCooldown_ - a_dt);
		const float scale = RE::bhkWorld::GetWorldScale();
		if (scale <= 0.0f) {
			return;
		}

		const auto travel = position - lastPosition;
		const float maxTravel = std::max(70.0f, 2.0f * a_commandSpeed * a_dt / scale + 22.0f);
		if (!sameCell || travel.SqrLength() > maxTravel * maxTravel) {
			previousVelocity_ = {};
			return;
		}

		const float approachSpeed = previousVelocity_.Dot(a_direction);
		previousVelocity_ = travel * (scale / a_dt);
		const float travelSpeed = previousVelocity_.Dot(a_direction);

		windDelay_ -= a_dt;
		if (cfg.speedVisuals && windDelay_ <= 0.0f && travelSpeed >= cfg.baseSpeed * 0.85f) {
			const auto center = position + RE::NiPoint3{ 0.0f, 0.0f, 102.0f };
			SpawnEffect(*cell, kWindMesh, center + a_direction * 130.0f, a_direction,
				a_boosting ? 1.32f : 1.0f, a_boosting ? 0.15f : 0.19f);
			windDelay_ = a_boosting ? 0.055f : 0.084f;
		}

		const float minImpactSpeed = std::max(9.0f, cfg.baseSpeed * 2.8f);
		if (!cfg.impactDamage || impactCooldown_ > 0.0f || approachSpeed < minImpactSpeed ||
		    a_commandSpeed < minImpactSpeed || travelSpeed > approachSpeed * 0.82f) {
			return;
		}

		const RE::NiPoint3 torso{ 0.0f, 0.0f, 62.0f };
		const float reach = std::clamp(a_controller.radius / scale + 10.0f, 26.0f, 50.0f);
		const auto impact = FindImpact(
			a_player, a_controller, lastPosition + torso, position + torso + a_direction * reach, a_direction, scale);
		if (impact) {
			const float power = std::clamp(approachSpeed / (cfg.baseSpeed * 5.0f), 0.65f, 1.5f);
			impactCooldown_ = 0.85f;
			previousVelocity_ = {};
			FlightAudio::PlaySonicBoom();
			if (cfg.speedVisuals) {
				SpawnEffect(*cell, kWaveMesh, impact->position + impact->normal * 16.0f, impact->normal, 1.65f, 0.42f);
			}
			QueueImpactDamage(a_player, *impact, power, a_direction);
		}
	}
}
