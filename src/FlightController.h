#pragma once

namespace FlightArmor
{
	class FlightController final : public RE::BSTEventSink<RE::TESEquipEvent>
	{
	public:
		static constexpr std::string_view kPluginName{ "SkyrimVRFlightArmor.esp" };
		static constexpr RE::FormID       kNormalRingLocalId{ 0x800 };
		static constexpr RE::FormID       kFastRingLocalId{ 0x801 };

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
			kFast = 2
		};

		FlightController() = default;

		static void PlayerUpdateHook(RE::PlayerCharacter* a_player, float a_delta);
		static inline REL::Relocation<decltype(PlayerUpdateHook)> origPlayerUpdate_;

		void OnPrePlayerUpdate(RE::PlayerCharacter* a_player);
		void OnPostPlayerUpdate(RE::PlayerCharacter* a_player, float a_delta);
		void RefreshEquippedStateNoAlloc(RE::PlayerCharacter* a_player);
		void EnsurePlayerHasFlightItems(RE::PlayerCharacter* a_player);
		void ExitFlight(RE::PlayerCharacter* a_player, RE::bhkCharacterController* a_controller);
		void RecordPerfSample(double a_elapsedUs, float a_dt);

		[[nodiscard]] static bool CanFlyNow(RE::PlayerCharacter* a_player);
		static void               ComputeFlightBasis(
						  RE::PlayerCharacter* a_player,
						  RE::NiPoint3&        a_outForward,
						  RE::NiPoint3&        a_outRight);

		RE::TESObjectARMO* normalRing_{ nullptr };
		RE::TESObjectARMO* fastRing_{ nullptr };

		EquippedTier equippedTier_{ EquippedTier::kNone };
		bool         wasFlying_{ false };
		bool         sprintExhausted_{ false };
		float        savedGravity_{ 1.0f };
		RE::NiPoint3 currentVelocity_{ 0.0f, 0.0f, 0.0f };

		// Optional debug profiler accumulators (only updated when bDebugLogging = true).
		float         perfWindowSec_{ 0.0f };
		std::uint32_t perfSamples_{ 0 };
		double        perfTotalUs_{ 0.0 };
		double        perfMaxUs_{ 0.0 };
	};
}
