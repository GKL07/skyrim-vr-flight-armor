#pragma once

#include "FlightVisuals.h"

namespace FlightArmor
{
	class FlightEffects
	{
	public:
		static void ConnectDismemberingFramework();
		void Reset();
		void UpdateIdle(RE::PlayerCharacter& a_player, float a_dt);
		void PlaySonicBoom(const RE::NiPoint3& a_direction);
		void Update(
			RE::PlayerCharacter& a_player, RE::bhkCharacterController& a_controller,
			const RE::NiPoint3& a_direction, float a_commandSpeed, bool a_boosting, float a_dt);

	private:
		void ResetMotion();

		FlightVisuals visuals_;
		RE::NiPoint3  physicsPosition_{};
		RE::NiPoint3  recentVelocity_{};
		RE::FormID    previousCell_{};
		float         sampleTime_{};
		float         impactCooldown_{};
		bool          impactLatched_{};
	};
}
