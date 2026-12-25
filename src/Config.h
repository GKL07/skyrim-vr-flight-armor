#pragma once

namespace FlightArmor
{
	struct Config
	{
		// Automatically grant missing flight items on new game or save load.
		bool autoGrantItems{ true };

		// Base 1x flight speed in Havok meters/second (~5.3 is vanilla run speed, ~7.1 is sprint).
		float baseSpeed{ 7.5f };

		// Multiplier applied when wearing "Flight VR x2".
		float fastRingMultiplier{ 2.0f };

		// Speed multiplier while crouching/sneaking (thumbstick, button, or physical VR crouch).
		float crouchSpeedMultiplier{ 0.35f };

		// Speed multiplier while sprinting.
		float sprintSpeedMultiplier{ 1.8f };

		// Flight VR x5 sound volume (0 = muted).
		float boostEffectsVolume{ 0.48f };
		bool speedVisuals{ true };
		bool impactDamage{ true };

		// Stamina drained per second when sprinting in mid-air (only used if the engine
		// is not already draining stamina via native IsSprinting()).
		float sprintStaminaDrainPerSec{ 14.0f };

		// Minimum stamina required to start sprinting again after exhausting stamina.
		float sprintMinStaminaToStart{ 10.0f };

		// Stick deadzone (0..1) below which input is treated as zero (hover in place).
		float inputDeadzone{ 0.08f };

		// Exponential velocity smoothing rate while accelerating/steering (higher = snappier).
		float accelerationSmoothing{ 10.0f };

		// Exponential velocity smoothing rate when releasing stick to hover (higher = quicker stop).
		float hoverDecelerationSmoothing{ 8.5f };

		// Enable verbose diagnostic logging to Documents/My Games/Skyrim VR/SKSE/SkyrimVRFlightArmor.log.
		bool debugLogging{ false };

		static Config& Get();
		void           LoadFromFile(const std::filesystem::path& a_path);
	};
}
