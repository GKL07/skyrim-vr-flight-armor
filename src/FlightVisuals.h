#pragma once

#include <array>

namespace FlightArmor
{
	class FlightVisuals
	{
	public:
		void StartSonicBoom(const RE::NiPoint3& a_direction);
		void StartImpact(const RE::NiPoint3& a_position, const RE::NiPoint3& a_normal);
		void Update(RE::PlayerCharacter& a_player, float a_windStrength, bool a_boosting, float a_dt);
		void Reset();

	private:
		struct Model
		{
			RE::NiPointer<RE::NiNode> node;
			bool attempted{};

			bool Load(const char* a_path);
			void Place(RE::NiNode& a_parent, const RE::NiTransform& a_worldPose);
			void Detach();
		};

		struct Burst
		{
			Model model;
			RE::NiPoint3 position{};
			RE::NiPoint3 direction{};
			float time{};
			bool active{};
		};

		static void DrawBurst(
			Burst& a_burst, RE::NiNode& a_root, const RE::NiPoint3& a_eye, bool a_sonicBoom, float a_dt);

		std::array<Model, 2> wind_;
		Burst sonic_;
		Burst impact_;
		float windPhase_{};
		bool windVisible_{};
	};
}
