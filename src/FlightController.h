#pragma once

#include "FlightEffects.h"

#include <array>

namespace FlightArmor
{
	class FlightController final : public RE::BSTEventSink<RE::TESEquipEvent>
	{
	public:
		static constexpr std::string_view kPluginName{ "SkyrimVRFlightArmor.esp" };

		static FlightController& Get();

		void Install();
		void OnDataLoaded();
		void OnPreLoadGame();
		void OnPostLoadOrNewGame();

		RE::BSEventNotifyControl ProcessEvent(
			const RE::TESEquipEvent*               a_event,
			RE::BSTEventSource<RE::TESEquipEvent>* a_source) override;

	private:
		enum class EquippedTier : std::uint8_t
		{
			kNone = 0,
			kNormal = 1,
			kFast = 2,
			kBoost = 3
		};

		struct FlightItem
		{
			RE::FormID localId;
			EquippedTier tier;
			RE::TESObjectARMO* armor{};
		};

		FlightController() = default;

		static void PlayerUpdateHook(RE::PlayerCharacter* a_player, float a_delta);
		static inline REL::Relocation<decltype(PlayerUpdateHook)> origPlayerUpdate_;

		void OnPrePlayerUpdate(RE::PlayerCharacter* a_player);
		void OnPostPlayerUpdate(RE::PlayerCharacter* a_player, float a_delta);
		void RefreshEquippedStateNoAlloc(RE::PlayerCharacter* a_player);
		void EnsurePlayerHasFlightItems(RE::PlayerCharacter* a_player);
		[[nodiscard]] EquippedTier GetTier(RE::FormID a_formId) const;
		void SetEquippedTier(EquippedTier a_tier);
		void ExitFlight(RE::PlayerCharacter* a_player, RE::bhkCharacterController* a_controller);
		void RecordPerfSample(double a_elapsedUs, float a_dt);

		[[nodiscard]] static bool CanFlyNow(RE::PlayerCharacter* a_player);
		static void               ComputeFlightBasis(
						  RE::PlayerCharacter* a_player,
						  RE::NiPoint3&        a_outForward,
						  RE::NiPoint3&        a_outRight);

		std::array<FlightItem, 3> items_{ {
			{ 0x800, EquippedTier::kNormal },
			{ 0x801, EquippedTier::kFast },
			{ 0x802, EquippedTier::kBoost }
		} };

		EquippedTier equippedTier_{ EquippedTier::kNone };
		bool         wasFlying_{ false };
		bool         sprintExhausted_{ false };
		bool         boostSprinting_{ false };
		FlightEffects effects_;
		float        savedGravity_{ 1.0f };
		RE::NiPoint3 currentVelocity_{ 0.0f, 0.0f, 0.0f };

		// Optional debug profiler accumulators (only updated when bDebugLogging = true).
		float         perfWindowSec_{ 0.0f };
		std::uint32_t perfSamples_{ 0 };
		double        perfTotalUs_{ 0.0 };
		double        perfMaxUs_{ 0.0 };
	};
}
