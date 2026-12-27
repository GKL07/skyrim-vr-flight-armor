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
		RE::BGSSoundDescriptorForm* impactSound{};
		std::array<RE::BSSoundHandle, 2> wind;
		RE::BSSoundHandle gust;
		RE::BSSoundHandle boom;
		RE::BSSoundHandle impact;
		float windGain{};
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

		bool Play(RE::BSSoundHandle& a_handle, RE::BGSSoundDescriptorForm& a_sound, float a_gain,
			const RE::NiPoint3* a_position = nullptr)
		{
			auto* manager = RE::BSAudioManager::GetSingleton();
			if (!manager) {
				return false;
			}

			Stop(a_handle);
			if (!manager->GetSoundHandle(a_handle, &a_sound)) {
				return false;
			}
			if (a_position && !a_handle.SetPosition(*a_position)) {
				logger::warn("Skyrim rejected the flight sound position.");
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
		impactSound = data->LookupForm<RE::BGSSoundDescriptorForm>(0x807, plugin);
		logger::info("Flight x5 game audio descriptors resolved (wind={}, gust={}, boom={}, impact={}).",
			windSound != nullptr, gustSound != nullptr, boomSound != nullptr, impactSound != nullptr);
		return windSound && gustSound && boomSound && impactSound;
	}

	void PlayEquipGust()
	{
		if (volume > 0.0f && gustSound && !Play(gust, *gustSound, 0.85f)) {
			logger::warn("Skyrim audio rejected the flight equip gust.");
		}
	}

	void PlaySonicBoom(const RE::NiPoint3& a_position)
	{
		if (volume > 0.0f && boomSound) {
			if (Play(boom, *boomSound, 1.0f, &a_position)) {
				logger::info("Flight boom sound queued by Skyrim audio.");
				boomCheckTime = 0.16f;
			} else {
				logger::warn("Skyrim audio rejected the flight boom.");
			}
		}
	}

	void PlayImpact(const RE::NiPoint3& a_position)
	{
		if (volume <= 0.0f) {
			return;
		}
		if (!impactSound || !Play(impact, *impactSound, 0.82f, &a_position)) {
			logger::warn("Flight impact sound unavailable. Falling back to the boost sound.");
			PlaySonicBoom(a_position);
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

	void UpdateWind(float a_speedFraction, float a_dt)
	{
		if (!windSound || volume <= 0.0f) {
			return;
		}

		const float target = 0.46f * std::clamp(a_speedFraction, 0.0f, 1.6f);
		const float previous = windGain;
		windGain += (target - windGain) * (1.0f - std::exp(-14.0f * a_dt));
		if (target == 0.0f && windGain < 0.01f) {
			StopWind();
			return;
		}
		if (windActive && previous != windGain) {
			for (auto& voice : wind) {
				if (voice.IsValid()) {
					voice.SetVolume(windGain * volume);
				}
			}
		}
		// Let the current voices fade out without starting another sample at rest.
		if (target == 0.0f) {
			return;
		}
		nextWindTime -= a_dt;
		if (nextWindTime > 0.0f) {
			return;
		}

		// Short overlapping sounds run dry if the game stops updating the player.
		auto& voice = wind[nextWindVoice];
		if (Play(voice, *windSound, windGain)) {
			nextWindVoice = (nextWindVoice + 1) % wind.size();
			nextWindTime = 0.46f - 0.06f * std::clamp(a_speedFraction - 1.0f, 0.0f, 0.6f);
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
		windGain = 0.0f;
		nextWindTime = 0.0f;
	}

	void Reset()
	{
		StopWind();
		Stop(gust);
		Stop(boom);
		Stop(impact);
		boomCheckTime = 0.0f;
	}
}
