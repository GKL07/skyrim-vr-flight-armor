#pragma once

namespace FlightArmor::FlightAudio
{
	[[nodiscard]] bool Initialize(float a_volume);
	void PlayEquipGust();
	void PlaySonicBoom();
	void Tick(float a_dt);
	void UpdateWind(float a_speedFraction, bool a_boosting, float a_dt);
	void StopWind();
	void Reset();
}
