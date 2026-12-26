#include "FlightAudio.h"

#include "FlightController.h"

#include <RE/B/BSAudioManager.h>
#include <RE/B/BGSSoundDescriptorForm.h>
#include <RE/B/BSSoundHandle.h>

namespace FlightArmor::FlightAudio
{
	namespace
	{
		RE::BGSSoundDescriptorForm* windSound{};
		RE::BGSSoundDescriptorForm* gustSound{};
		RE::BGSSoundDescriptorForm* boomSound{};
		std::array<RE::BSSoundHandle, 2> wind;
		RE::BSSoundHandle gust;
		RE::BSSoundHandle boom;
		float volume{};
		float nextWindTime{};
		float boomCheckTime{};
		std::size_t nextWindVoice{};
		bool windActive{};
		bool reportedWindFailure{};

		void Stop(RE::BSSoundHandle& a_handle)
		{
			if (a_handle.IsValid()) {
				a_handle.Stop();
			}
			a_handle = RE::BSSoundHandle{};
		}

		bool Play(RE::BSSoundHandle& a_handle, RE::BGSSoundDescriptorForm& a_sound, float a_gain)
		{
			auto* manager = RE::BSAudioManager::GetSingleton();
			if (!manager) {
				return false;
			}

			Stop(a_handle);
			if (!manager->GetSoundHandle(a_handle, &a_sound)) {
				return false;
			}
			a_handle.SetVolume(a_gain * volume);
			return a_handle.Play();
		}
	}

	bool Initialize(float a_volume)
	{
		volume = a_volume;
		if (volume <= 0.0f) {
			return true;
		}
		auto* data = RE::TESDataHandler::GetSingleton();
		if (!data) {
			return false;
		}
		const auto plugin = FlightController::kPluginName;
		windSound = data->LookupForm<RE::BGSSoundDescriptorForm>(0x804, plugin);
		gustSound = data->LookupForm<RE::BGSSoundDescriptorForm>(0x805, plugin);
		boomSound = data->LookupForm<RE::BGSSoundDescriptorForm>(0x806, plugin);
		logger::info("Flight x5 game audio descriptors resolved (wind={}, gust={}, boom={}).",
			windSound != nullptr, gustSound != nullptr, boomSound != nullptr);
		return windSound && gustSound && boomSound;
	}

	void PlayEquipGust()
	{
		if (volume > 0.0f && gustSound && !Play(gust, *gustSound, 0.85f)) {
			logger::warn("Skyrim audio rejected the flight equip gust.");
		}
	}

	void PlaySonicBoom()
	{
		if (volume > 0.0f && boomSound) {
			if (Play(boom, *boomSound, 1.0f)) {
				logger::info("Flight boom sound queued by Skyrim audio.");
				boomCheckTime = 0.16f;
			} else {
				logger::warn("Skyrim audio rejected the flight boom.");
			}
		}
	}

	void Tick(float a_dt)
	{
		if (boomCheckTime <= 0.0f) {
			return;
		}
		boomCheckTime -= a_dt;
		if (boomCheckTime <= 0.0f) {
			logger::info("Flight boom game audio status (playing={}, duration={} ms).",
				boom.IsPlaying(), boom.IsValid() ? boom.GetDuration() : 0);
		}
	}

	void UpdateWind(float a_speedFraction, bool a_boosting, float a_dt)
	{
		if (!windSound || volume <= 0.0f || a_speedFraction < 0.03f) {
			StopWind();
			return;
		}

		const float speed = std::clamp(a_speedFraction, 0.0f, 1.0f);
		const float gain = speed * (a_boosting ? 0.95f : 0.60f);
		nextWindTime -= a_dt;
		if (nextWindTime > 0.0f) {
			return;
		}

		// Short overlapping sounds run dry if the game stops updating the player.
		auto& voice = wind[nextWindVoice];
		if (Play(voice, *windSound, gain)) {
			nextWindVoice = (nextWindVoice + 1) % wind.size();
			nextWindTime = a_boosting ? 0.40f : 0.49f;
			windActive = true;
		} else {
			if (!reportedWindFailure) {
				logger::warn("Skyrim audio rejected the flight wind.");
				reportedWindFailure = true;
			}
			nextWindTime = 1.0f;
		}
	}

	void StopWind()
	{
		if (windActive) {
			for (auto& voice : wind) {
				Stop(voice);
			}
			windActive = false;
		}
		nextWindTime = 0.0f;
	}

	void Reset()
	{
		StopWind();
		Stop(gust);
		Stop(boom);
		boomCheckTime = 0.0f;
	}
}
