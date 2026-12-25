#pragma once

namespace FlightArmor::FlightAudio
{
	[[nodiscard]] bool Initialize(float a_volume);
	void PlayEquipGust();
	void PlaySonicBoom();
	void UpdateWind(float a_speedFraction, bool a_boosting);
	void StopWind();
	void Reset();
}
