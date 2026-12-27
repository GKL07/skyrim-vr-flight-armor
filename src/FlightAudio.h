#pragma once

namespace FlightArmor::FlightAudio
{
	[[nodiscard]] bool Initialize(float a_volume);
	void PlayEquipGust();
	void PlaySonicBoom(const RE::NiPoint3& a_position);
	void PlayImpact(const RE::NiPoint3& a_position);
	void Tick(float a_dt);
	void UpdateWind(float a_speedFraction, float a_dt);
	void StopWind();
	void Reset();
}
