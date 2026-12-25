#include "FlightAudio.h"

#include <Windows.h>
#include <xaudio2.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numbers>

namespace FlightArmor::FlightAudio
{
	namespace
	{
		constexpr UINT32 kSampleRate = 24000;
		constexpr UINT32 kWindBlock = kSampleRate * 80 / 1000;

		struct Audio
		{
			IXAudio2* engine{};
			IXAudio2MasteringVoice* master{};
			IXAudio2SourceVoice* wind{};
			IXAudio2SourceVoice* gust{};
			IXAudio2SourceVoice* boom{};
			std::array<float, 20 * kWindBlock> windSamples{};
			std::array<float, kSampleRate / 2> gustSamples{};
			std::array<float, kSampleRate * 3 / 4> boomSamples{};
			UINT32 nextWindSample{};
			bool windPlaying{};

			~Audio()
			{
				for (auto* voice : { wind, gust, boom }) {
					if (voice) {
						voice->DestroyVoice();
					}
				}
				if (master) {
					master->DestroyVoice();
				}
				if (engine) {
					engine->Release();
				}
			}
		};

		// SKSE keeps the plugin loaded for the life of Skyrim. Keep sample memory alive
		// for the audio thread and avoid draining XAudio2 from DLL process-detach.
		Audio* audio{};

		void GenerateSounds(Audio& a_audio)
		{
			// Deterministic noise with a low-pass filter for the body of the wind.
			std::uint32_t seed = 49;
			float low = 0.0f;
			auto noise = [&]() {
				seed = seed * 1664525u + 1013904223u;
				const float white = static_cast<float>(seed >> 16) / 32768.0f - 1.0f;
				low += 0.07f * (white - low);
				return 0.78f * low + 0.16f * white;
			};

			constexpr float tau = 2.0f * std::numbers::pi_v<float>;
			for (std::size_t i = 0; i < a_audio.windSamples.size(); ++i) {
				const float cycle = static_cast<float>(i) / static_cast<float>(a_audio.windSamples.size());
				a_audio.windSamples[i] = noise() * (0.64f + 0.18f * std::sin(3.0f * tau * cycle));
			}

			// Bring the ends of the wind loop to zero to avoid a click at the seam.
			constexpr std::size_t fadeSamples = kSampleRate / 500;
			for (std::size_t i = 0; i < fadeSamples; ++i) {
				const float gain = static_cast<float>(i) / static_cast<float>(fadeSamples);
				a_audio.windSamples[i] *= gain;
				a_audio.windSamples[a_audio.windSamples.size() - 1 - i] *= gain;
			}

			for (std::size_t i = 0; i < a_audio.gustSamples.size(); ++i) {
				const float t = static_cast<float>(i) / static_cast<float>(a_audio.gustSamples.size());
				a_audio.gustSamples[i] = noise() * 0.8f * std::sin(std::numbers::pi_v<float> * t) * (1.0f - t);
			}

			for (std::size_t i = 0; i < a_audio.boomSamples.size(); ++i) {
				const float t = static_cast<float>(i) / kSampleRate;
				const float attack = std::min(t / 0.004f, 1.0f);
				const float tail = std::min((0.75f - t) / 0.05f, 1.0f);
				const float thump = 0.47f * std::sin(tau * (64.0f - 19.0f * t) * t) * std::exp(-10.0f * t);
				const float crack = noise() * (0.9f * std::exp(-32.0f * t) + 0.22f * std::exp(-5.0f * t));
				a_audio.boomSamples[i] = attack * tail * (thump + crack);
			}
		}

		void StopVoice(IXAudio2SourceVoice& a_voice)
		{
			a_voice.Stop();
			a_voice.FlushSourceBuffers();
		}

		template <std::size_t Size>
		void PlayOneShot(IXAudio2SourceVoice& a_voice, const std::array<float, Size>& a_samples)
		{
			StopVoice(a_voice);
			XAUDIO2_BUFFER buffer{};
			buffer.Flags = XAUDIO2_END_OF_STREAM;
			buffer.AudioBytes = static_cast<UINT32>(a_samples.size() * sizeof(float));
			buffer.pAudioData = reinterpret_cast<const BYTE*>(a_samples.data());
			if (SUCCEEDED(a_voice.SubmitSourceBuffer(&buffer))) {
				a_voice.Start();
			}
		}
	}

	bool Initialize(float a_volume)
	{
		if (audio || a_volume <= 0.0f) {
			return true;
		}

		auto state = std::make_unique<Audio>();
		WAVEFORMATEX format{};
		format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
		format.nChannels = 1;
		format.nSamplesPerSec = kSampleRate;
		format.wBitsPerSample = 32;
		format.nBlockAlign = 4;
		format.nAvgBytesPerSec = kSampleRate * format.nBlockAlign;

		if (FAILED(XAudio2Create(&state->engine)) ||
		    FAILED(state->engine->CreateMasteringVoice(&state->master)) ||
		    FAILED(state->engine->CreateSourceVoice(&state->wind, &format)) ||
		    FAILED(state->engine->CreateSourceVoice(&state->gust, &format)) ||
		    FAILED(state->engine->CreateSourceVoice(&state->boom, &format))) {
			return false;
		}

		GenerateSounds(*state);
		state->master->SetVolume(a_volume);
		audio = state.release();
		return true;
	}

	void PlayEquipGust()
	{
		if (audio) {
			PlayOneShot(*audio->gust, audio->gustSamples);
		}
	}

	void PlaySonicBoom()
	{
		if (audio) {
			PlayOneShot(*audio->boom, audio->boomSamples);
		}
	}

	void UpdateWind(float a_speedFraction, bool a_boosting)
	{
		if (!audio) {
			return;
		}

		const float speed = std::clamp(a_speedFraction, 0.0f, 1.0f);
		auto& voice = *audio->wind;
		voice.SetVolume(speed * (a_boosting ? 0.95f : 0.5f));
		voice.SetFrequencyRatio(0.8f + 0.2f * speed + (a_boosting ? 0.3f : 0.0f));

		// A short queue runs dry even if the player update stops during a pause or load.
		XAUDIO2_VOICE_STATE state{};
		voice.GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
		for (UINT32 count = state.BuffersQueued; count < 2; ++count) {
			XAUDIO2_BUFFER buffer{};
			buffer.AudioBytes = kWindBlock * sizeof(float);
			buffer.pAudioData = reinterpret_cast<const BYTE*>(audio->windSamples.data() + audio->nextWindSample);
			if (FAILED(voice.SubmitSourceBuffer(&buffer))) {
				break;
			}
			audio->nextWindSample = (audio->nextWindSample + kWindBlock) % static_cast<UINT32>(audio->windSamples.size());
		}
		if (!audio->windPlaying) {
			audio->windPlaying = SUCCEEDED(voice.Start());
		}
	}

	void StopWind()
	{
		if (audio && audio->windPlaying) {
			StopVoice(*audio->wind);
			audio->windPlaying = false;
		}
	}

	void Reset()
	{
		if (audio) {
			StopWind();
			StopVoice(*audio->gust);
			StopVoice(*audio->boom);
		}
	}
}
