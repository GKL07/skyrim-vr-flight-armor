#include "FlightController.h"

#include "Config.h"

namespace FlightArmor
{
	namespace
	{
		RE::NiPoint3 SafeNormalize(const RE::NiPoint3& a_vec, const RE::NiPoint3& a_fallback)
		{
			const float lenSq = a_vec.x * a_vec.x + a_vec.y * a_vec.y + a_vec.z * a_vec.z;
			if (lenSq > 1e-6f) {
				const float invLen = 1.0f / std::sqrt(lenSq);
				return { a_vec.x * invLen, a_vec.y * invLen, a_vec.z * invLen };
			}
			return a_fallback;
		}

		RE::NiPoint3 HkToNiPoint3(const RE::hkVector4& a_v)
		{
			alignas(16) float elems[4]{};
			_mm_store_ps(elems, a_v.quad);
			return { elems[0], elems[1], elems[2] };
		}
	}

	FlightController& FlightController::Get()
	{
		static FlightController instance;
		return instance;
	}

	void FlightController::Install()
	{
		// Verified in CommonLibSSE-NG (src/RE/A/Actor.cpp):
		// Actor::Update(float) is vtable slot 0x0AD on SE/AE and 0x0AF on Skyrim VR.
		const std::size_t               updateIndex = REL::Relocate<std::size_t>(0x0AD, 0x0AD, 0x0AF);
		REL::Relocation<std::uintptr_t> playerVtbl{ RE::PlayerCharacter::VTABLE[0] };
		origPlayerUpdate_ = playerVtbl.write_vfunc(updateIndex, PlayerUpdateHook);

		logger::info(
			"Installed PlayerCharacter::Update vtable hook at slot 0x{:X} (VR={}).",
			updateIndex,
			REL::Module::IsVR());
	}

	void FlightController::OnDataLoaded()
	{
		auto* dataHandler = RE::TESDataHandler::GetSingleton();
		if (!dataHandler) {
			logger::error("TESDataHandler singleton unavailable during kDataLoaded.");
			return;
		}

		normalRing_ = dataHandler->LookupForm<RE::TESObjectARMO>(kNormalRingLocalId, kPluginName);
		fastRing_ = dataHandler->LookupForm<RE::TESObjectARMO>(kFastRingLocalId, kPluginName);

		if (!normalRing_ || !fastRing_) {
			logger::error(
				"Failed to resolve flight items from '{}' (normal={}, fast={}). Ensure the ESP is enabled in MO2.",
				kPluginName,
				normalRing_ != nullptr,
				fastRing_ != nullptr);
			return;
		}

		logger::info(
			"Resolved flight armor forms: '{}' (0x{:08X}), '{}' (0x{:08X}).",
			normalRing_->GetName(),
			normalRing_->GetFormID(),
			fastRing_->GetName(),
			fastRing_->GetFormID());

		if (auto* eventHolder = RE::ScriptEventSourceHolder::GetSingleton()) {
			eventHolder->AddEventSink<RE::TESEquipEvent>(this);
			logger::info("Registered TESEquipEvent sink.");
		}
	}

	void FlightController::OnPreLoadGame()
	{
		wasFlying_ = false;
		sprintExhausted_ = false;
		equippedTier_ = EquippedTier::kNone;
		savedGravity_ = 1.0f;
		currentVelocity_ = { 0.0f, 0.0f, 0.0f };
		perfWindowSec_ = 0.0f;
		perfSamples_ = 0;
		perfTotalUs_ = 0.0;
		perfMaxUs_ = 0.0;
	}

	void FlightController::OnPostLoadOrNewGame()
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player || !normalRing_ || !fastRing_) {
			return;
		}

		if (Config::Get().autoGrantItems) {
			EnsurePlayerHasFlightItems(player);
		}
		RefreshEquippedStateNoAlloc(player);
	}

	void FlightController::EnsurePlayerHasFlightItems(RE::PlayerCharacter* a_player)
	{
		const auto normalId = normalRing_->GetFormID();
		const auto fastId = fastRing_->GetFormID();

		bool hasNormal = false;
		bool hasFast = false;

		if (auto* invChanges = a_player->GetInventoryChanges(true); invChanges && invChanges->entryList) {
			for (const auto* entry : *invChanges->entryList) {
				if (!entry || !entry->object || entry->countDelta <= 0) {
					continue;
				}
				const auto fid = entry->object->GetFormID();
				if (fid == normalId) {
					hasNormal = true;
				} else if (fid == fastId) {
					hasFast = true;
				}
				if (hasNormal && hasFast) {
					break;
				}
			}
		} else {
			const auto counts = a_player->GetInventoryCounts([normalId, fastId](RE::TESBoundObject& a_obj) {
				const auto fid = a_obj.GetFormID();
				return fid == normalId || fid == fastId;
			});
			const auto itNormal = counts.find(normalRing_);
			const auto itFast = counts.find(fastRing_);
			hasNormal = (itNormal != counts.end() && itNormal->second > 0);
			hasFast = (itFast != counts.end() && itFast->second > 0);
		}

		if (!hasNormal) {
			a_player->AddObjectToContainer(normalRing_, nullptr, 1, nullptr);
			logger::info("Granted '{}' to player inventory.", normalRing_->GetName());
		}
		if (!hasFast) {
			a_player->AddObjectToContainer(fastRing_, nullptr, 1, nullptr);
			logger::info("Granted '{}' to player inventory.", fastRing_->GetName());
		}
	}

	void FlightController::RefreshEquippedStateNoAlloc(RE::PlayerCharacter* a_player)
	{
		if (!a_player || !normalRing_ || !fastRing_) {
			equippedTier_ = EquippedTier::kNone;
			return;
		}

		const auto normalId = normalRing_->GetFormID();
		const auto fastId = fastRing_->GetFormID();

		// Walk InventoryChanges directly with zero heap allocations or ExtraDataList copies.
		EquippedTier detected = EquippedTier::kNone;
		if (auto* invChanges = a_player->GetInventoryChanges(true); invChanges && invChanges->entryList) {
			for (const auto* entry : *invChanges->entryList) {
				if (!entry || !entry->object || entry->countDelta <= 0) {
					continue;
				}
				const auto fid = entry->object->GetFormID();
				if (fid == fastId && entry->IsWorn()) {
					detected = EquippedTier::kFast;
					break;
				}
				if (fid == normalId && entry->IsWorn()) {
					detected = EquippedTier::kNormal;
				}
			}
		}

		if (detected != equippedTier_ && Config::Get().debugLogging) {
			logger::info("Equipped flight tier synced on load -> {}", static_cast<int>(detected));
		}
		equippedTier_ = detected;
	}

	RE::BSEventNotifyControl FlightController::ProcessEvent(
		const RE::TESEquipEvent* a_event,
		RE::BSTEventSource<RE::TESEquipEvent>*)
	{
		if (!a_event || !a_event->actor || !a_event->actor->IsPlayerRef()) {
			return RE::BSEventNotifyControl::kContinue;
		}
		if (!normalRing_ || !fastRing_) {
			return RE::BSEventNotifyControl::kContinue;
		}

		const auto baseId = a_event->baseObject;
		const auto normalId = normalRing_->GetFormID();
		const auto fastId = fastRing_->GetFormID();

		if (baseId != normalId && baseId != fastId) {
			return RE::BSEventNotifyControl::kContinue;
		}

		if (a_event->equipped) {
			equippedTier_ = (baseId == fastId) ? EquippedTier::kFast : EquippedTier::kNormal;
		} else {
			if ((baseId == fastId && equippedTier_ == EquippedTier::kFast) ||
			    (baseId == normalId && equippedTier_ == EquippedTier::kNormal)) {
				equippedTier_ = EquippedTier::kNone;
			}
		}

		if (Config::Get().debugLogging) {
			logger::info(
				"TESEquipEvent: form=0x{:08X} equipped={} -> tier={}",
				baseId,
				a_event->equipped,
				static_cast<int>(equippedTier_));
		}

		return RE::BSEventNotifyControl::kContinue;
	}

	bool FlightController::CanFlyNow(RE::PlayerCharacter* a_player)
	{
		if (!a_player || a_player->IsInKillMove()) {
			return false;
		}

		// Pure lock-free ActorState bitfield checks (no ExtraDataList RW lock or engine calls).
		// SIT_SLEEP_STATE::kNormal excludes both furniture sitting/sleeping and mounted riding
		// (kRidingMount == kIsSitting), and KNOCK_STATE_ENUM::kNormal excludes ragdoll/knockdown.
		if (const auto* actorState = a_player->AsActorState()) {
			if (actorState->GetLifeState() != RE::ACTOR_LIFE_STATE::kAlive ||
			    actorState->GetSitSleepState() != RE::SIT_SLEEP_STATE::kNormal ||
			    actorState->GetKnockState() != RE::KNOCK_STATE_ENUM::kNormal) {
				return false;
			}
		}

		if (auto* ui = RE::UI::GetSingleton()) {
			if (ui->GameIsPaused() || ui->IsApplicationMenuOpen() ||
			    ui->IsItemMenuOpen() || ui->IsModalMenuOpen()) {
				return false;
			}
		}

		return true;
	}

	void FlightController::ComputeFlightBasis(
		RE::PlayerCharacter* a_player,
		RE::NiPoint3&        a_outForward,
		RE::NiPoint3&        a_outRight)
	{
		// In Skyrim VR, HmdNode->world.rotate follows standard Skyrim axes:
		//   GetVectorX() = +Right, GetVectorY() = +Forward (3D gaze), GetVectorZ() = +Up.
		if (REL::Module::IsVR()) {
			if (const auto* vrNodes = a_player->GetVRNodeData(); vrNodes && vrNodes->HmdNode) {
				const auto& rot = vrNodes->HmdNode->world.rotate;
				a_outForward = SafeNormalize(rot.GetVectorY(), { 0.0f, 1.0f, 0.0f });

				// Flatten strafe right onto the horizontal plane so head roll doesn't drift vertically.
				const auto         rawRight = rot.GetVectorX();
				const RE::NiPoint3 horizRight{ rawRight.x, rawRight.y, 0.0f };
				if (horizRight.x * horizRight.x + horizRight.y * horizRight.y > 1e-4f) {
					a_outRight = SafeNormalize(horizRight, { 1.0f, 0.0f, 0.0f });
				} else {
					a_outRight = SafeNormalize(rawRight, { 1.0f, 0.0f, 0.0f });
				}
				return;
			}
		}

		// Fallback for flat Skyrim or before VR nodes initialize.
		const float pitch = -a_player->GetAngleX();
		const float yaw = a_player->GetAngleZ();
		const float cosPitch = std::cos(pitch);
		a_outForward = SafeNormalize(
			{ std::sin(yaw) * cosPitch, std::cos(yaw) * cosPitch, std::sin(pitch) },
			{ 0.0f, 1.0f, 0.0f });
		a_outRight = SafeNormalize({ std::cos(yaw), -std::sin(yaw), 0.0f }, { 1.0f, 0.0f, 0.0f });
	}

	void FlightController::ExitFlight(RE::PlayerCharacter* a_player, RE::bhkCharacterController* a_controller)
	{
		if (a_controller) {
			a_controller->gravity = (savedGravity_ > 0.01f) ? savedGravity_ : 1.0f;
			a_controller->fallTime = 0.0f;
			if (a_player) {
				a_controller->fallStartHeight = a_player->GetPositionZ();
			}
		}
		currentVelocity_ = { 0.0f, 0.0f, 0.0f };
		sprintExhausted_ = false;
		wasFlying_ = false;

		if (Config::Get().debugLogging) {
			logger::info("Exited flight; restored gravity={:.2f}.", savedGravity_);
		}
	}

	void FlightController::RecordPerfSample(double a_elapsedUs, float a_dt)
	{
		perfTotalUs_ += a_elapsedUs;
		if (a_elapsedUs > perfMaxUs_) {
			perfMaxUs_ = a_elapsedUs;
		}
		++perfSamples_;
		perfWindowSec_ += a_dt;

		if (perfWindowSec_ >= 5.0f && perfSamples_ > 0) {
			logger::info(
				"[perf] hook avg={:.2f} us, max={:.2f} us over {} frames (flying={})",
				perfTotalUs_ / static_cast<double>(perfSamples_),
				perfMaxUs_,
				perfSamples_,
				wasFlying_);
			perfWindowSec_ = 0.0f;
			perfSamples_ = 0;
			perfTotalUs_ = 0.0;
			perfMaxUs_ = 0.0;
		}
	}

	void FlightController::PlayerUpdateHook(RE::PlayerCharacter* a_player, float a_delta)
	{
		auto& self = FlightController::Get();

		// Ultra-fast idle path: when neither ring is worn and we aren't exiting flight,
		// do zero extra work around PlayerCharacter::Update.
		if (!a_player || (self.equippedTier_ == EquippedTier::kNone && !self.wasFlying_)) {
			origPlayerUpdate_(a_player, a_delta);
			return;
		}

		const bool profile = Config::Get().debugLogging;
		using Clock = std::chrono::steady_clock;
		Clock::time_point t0{};
		Clock::time_point t1{};

		if (profile) {
			t0 = Clock::now();
		}
		self.OnPrePlayerUpdate(a_player);
		if (profile) {
			t1 = Clock::now();
		}

		origPlayerUpdate_(a_player, a_delta);

		if (profile) {
			const auto t2 = Clock::now();
			self.OnPostPlayerUpdate(a_player, a_delta);
			const auto   t3 = Clock::now();
			const double us =
				std::chrono::duration<double, std::micro>((t1 - t0) + (t3 - t2)).count();
			self.RecordPerfSample(us, std::clamp(a_delta, 0.0001f, 0.1f));
		} else {
			self.OnPostPlayerUpdate(a_player, a_delta);
		}
	}

	void FlightController::OnPrePlayerUpdate(RE::PlayerCharacter* a_player)
	{
		// Keep gravity and fall tracking zeroed *before* PlayerCharacter::Update runs so the
		// engine doesn't inject a 1-frame downward gravity dip (reduces vertical view bobbing).
		if (!wasFlying_ || equippedTier_ == EquippedTier::kNone) {
			return;
		}

		if (auto* controller = a_player->GetCharController()) {
			controller->gravity = 0.0f;
			controller->fallTime = 0.0f;
			controller->fallStartHeight = a_player->GetPositionZ();
		}
	}

	void FlightController::OnPostPlayerUpdate(RE::PlayerCharacter* a_player, float a_delta)
	{
		if (!normalRing_ || !fastRing_) {
			return;
		}

		auto* controller = a_player->GetCharController();
		if (!controller) {
			return;
		}

		if (equippedTier_ == EquippedTier::kNone || !CanFlyNow(a_player)) {
			if (wasFlying_) {
				ExitFlight(a_player, controller);
			}
			return;
		}

		const float dt = std::clamp(a_delta, 0.0001f, 0.1f);
		const auto& cfg = Config::Get();

		if (!wasFlying_) {
			savedGravity_ = (controller->gravity > 0.01f) ? controller->gravity : 1.0f;
			RE::hkVector4 existingVel{};
			controller->GetLinearVelocityImpl(existingVel);
			currentVelocity_ = HkToNiPoint3(existingVel);
			wasFlying_ = true;

			if (cfg.debugLogging) {
				logger::info(
					"Entered flight (tier={}, savedGravity={:.2f}).",
					static_cast<int>(equippedTier_),
					savedGravity_);
			}
		}

		// Read analog movement input (works with both HMD-relative and Controller-relative VR movement).
		float moveX = 0.0f;
		float moveY = 0.0f;
		auto* controls = RE::PlayerControls::GetSingleton();
		if (controls) {
			moveX = controls->data.moveInputVec.x;
			moveY = controls->data.moveInputVec.y;
			if (controls->data.autoMove && std::abs(moveY) < cfg.inputDeadzone) {
				moveY = 1.0f;
			}
		}

		// Smooth radial deadzone so partial thumbstick tilt gives gentle slow movement.
		const float rawMag = std::hypot(moveX, moveY);
		float       scaledX = 0.0f;
		float       scaledY = 0.0f;
		bool        isMoving = false;
		if (rawMag > cfg.inputDeadzone) {
			const float denom = std::max(0.001f, 1.0f - cfg.inputDeadzone);
			const float rescaledMag = std::clamp((rawMag - cfg.inputDeadzone) / denom, 0.0f, 1.0f);
			const float scale = rescaledMag / rawMag;
			scaledX = moveX * scale;
			scaledY = moveY * scale;
			isMoving = true;
		}

		// Compute 3D flight velocity along the VR headset look direction.
		RE::NiPoint3 forward{ 0.0f, 1.0f, 0.0f };
		RE::NiPoint3 right{ 1.0f, 0.0f, 0.0f };
		ComputeFlightBasis(a_player, forward, right);

		RE::NiPoint3 moveDir{
			forward.x * scaledY + right.x * scaledX,
			forward.y * scaledY + right.y * scaledX,
			forward.z * scaledY + right.z * scaledX
		};

		const float dirLen = std::sqrt(
			moveDir.x * moveDir.x + moveDir.y * moveDir.y + moveDir.z * moveDir.z);
		if (dirLen > 1.0f) {
			moveDir.x /= dirLen;
			moveDir.y /= dirLen;
			moveDir.z /= dirLen;
		}

		// Compute effective flight speed with ring tier, crouch, and sprint modifiers.
		float speed = cfg.baseSpeed;
		if (equippedTier_ == EquippedTier::kFast) {
			speed *= cfg.fastRingMultiplier;
		}

		// Lock-free ActorState bitfield checks (covers thumbstick, button, and physical VR crouch).
		const auto* actorState = a_player->AsActorState();
		const bool  isCrouching = actorState && actorState->IsSneaking() && !actorState->IsSwimming();
		const bool  engineSprinting = actorState && actorState->IsSprinting();
		const bool  sprintHeld = controls && controls->sprintHandler && controls->sprintHandler->heldStateActive;

		if (isCrouching) {
			speed *= cfg.crouchSpeedMultiplier;
		} else if (isMoving) {
			if (engineSprinting) {
				// Skyrim's native sprint is active and already draining stamina normally.
				speed *= cfg.sprintSpeedMultiplier;
				sprintExhausted_ = false;
			} else if (sprintHeld) {
				if (RE::PlayerCharacter::IsGodMode()) {
					// In God Mode (tgm), sprint freely without draining or requiring stamina.
					speed *= cfg.sprintSpeedMultiplier;
					sprintExhausted_ = false;
				} else {
					// Skyrim often blocks native sprinting while airborne; apply sprint boost
					// with normal stamina drain and vanilla-like recovery threshold.
					auto*       avOwner = a_player->AsActorValueOwner();
					const float stamina = avOwner ? avOwner->GetActorValue(RE::ActorValue::kStamina) : 0.0f;

					if (sprintExhausted_ && stamina >= cfg.sprintMinStaminaToStart) {
						sprintExhausted_ = false;
					}

					if (!sprintExhausted_ && stamina > 0.5f) {
						speed *= cfg.sprintSpeedMultiplier;
						if (avOwner && cfg.sprintStaminaDrainPerSec > 0.0f) {
							const float drain = std::min(stamina, cfg.sprintStaminaDrainPerSec * dt);
							if (drain > 0.0f) {
								avOwner->ModActorValue(
									RE::ACTOR_VALUE_MODIFIER::kDamage,
									RE::ActorValue::kStamina,
									-drain);
							}
							if (stamina - drain <= 0.5f) {
								sprintExhausted_ = true;
							}
						}
					}
				}
			}
		}

		// Only poll stamina when actually recovering from sprint exhaustion.
		if (sprintExhausted_ && !sprintHeld && !engineSprinting) {
			if (const auto* avOwner = a_player->AsActorValueOwner()) {
				if (avOwner->GetActorValue(RE::ActorValue::kStamina) >= cfg.sprintMinStaminaToStart) {
					sprintExhausted_ = false;
				}
			}
		}

		const RE::NiPoint3 targetVelocity{
			moveDir.x * speed,
			moveDir.y * speed,
			moveDir.z * speed
		};

		// Frame-rate-independent exponential smoothing for silky VR comfort and crisp hovering.
		const float smoothRate = isMoving ? cfg.accelerationSmoothing : cfg.hoverDecelerationSmoothing;
		const float alpha = 1.0f - std::exp(-smoothRate * dt);
		currentVelocity_.x += (targetVelocity.x - currentVelocity_.x) * alpha;
		currentVelocity_.y += (targetVelocity.y - currentVelocity_.y) * alpha;
		currentVelocity_.z += (targetVelocity.z - currentVelocity_.z) * alpha;

		if (!isMoving) {
			const float speedSq =
				currentVelocity_.x * currentVelocity_.x +
				currentVelocity_.y * currentVelocity_.y +
				currentVelocity_.z * currentVelocity_.z;
			if (speedSq < 0.0004f) {
				currentVelocity_ = { 0.0f, 0.0f, 0.0f };
			}
		}

		// Drive the player's Havok character controller directly (NO invisible floor/static!).
		controller->gravity = 0.0f;
		controller->fallTime = 0.0f;
		controller->fallStartHeight = a_player->GetPositionZ();
		controller->context.currentState = RE::hkpCharacterStateTypes::kInAir;
		controller->wantState = RE::hkpCharacterStateTypes::kInAir;
		controller->velocityMod = RE::hkVector4{ 0.0f, 0.0f, 0.0f, 0.0f };

		const RE::hkVector4 hkVel{ currentVelocity_.x, currentVelocity_.y, currentVelocity_.z, 0.0f };
		controller->outVelocity = hkVel;
		controller->SetLinearVelocityImpl(hkVel);
	}
}
