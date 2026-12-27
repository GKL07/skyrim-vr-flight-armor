#pragma once

#include <array>

namespace FlightArmor
{
	class FlightVisuals
	{
	public:
		void StartSonicBoom(const RE::NiPoint3& a_position, const RE::NiPoint3& a_direction);
		void StartImpact(const RE::NiPoint3& a_position, const RE::NiPoint3& a_normal);
		void Update(RE::PlayerCharacter& a_player, float a_windStrength, float a_dt);
		void Reset();

	private:
		struct Model
		{
			RE::NiPointer<RE::NiNode> node;
			bool attempted{};

			bool Load(const char* a_path);
			void Place(RE::NiNode& a_parent, const RE::NiTransform& a_worldPose, float a_alpha);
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

		void DrawSonicBoom(RE::NiNode& a_root, float a_dt);
		void DrawImpact(RE::NiNode& a_root, float a_dt);

		std::array<Model, 2> wind_;
		Burst sonic_;
		Burst impact_;
		Model pressure_;
		float windPhase_{};
		float windStrength_{};
		bool windVisible_{};
	};
}
