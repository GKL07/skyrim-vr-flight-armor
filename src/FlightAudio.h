#pragma once

namespace FlightArmor::FlightAudio
{
	[[nodiscard]] bool Initialize(float a_volume);
	void PlayEquipGust();
	void PlaySonicBoom();
	void PlayImpact();
	void Tick(float a_dt);
	void UpdateWind(float a_speedFraction, float a_dt);
	void StopWind();
	void Reset();
}
