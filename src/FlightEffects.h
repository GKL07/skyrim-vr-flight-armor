#pragma once

namespace FlightArmor
{
	class FlightEffects
	{
	public:
		static void ConnectDismemberingFramework();
		void ResetMotion();
		void PlaySonicBoom(RE::PlayerCharacter& a_player, const RE::NiPoint3& a_direction) const;
		void Update(
			RE::PlayerCharacter& a_player, RE::bhkCharacterController& a_controller,
			const RE::NiPoint3& a_direction, float a_commandSpeed, bool a_boosting, float a_dt);

	private:
		RE::NiPoint3 previousPosition_{};
		RE::NiPoint3 previousVelocity_{};
		RE::FormID   previousCell_{};
		float        windDelay_{};
		float        impactCooldown_{};
	};
}
