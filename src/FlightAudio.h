#pragma once

namespace FlightArmor::FlightAudio
{
	void Initialize(float a_volume);
	void PlayEquipGust();
	void PlaySonicBoom();
	void UpdateWind(float a_speedFraction, bool a_boosting);
	void StopWind();
	void Reset();
}
