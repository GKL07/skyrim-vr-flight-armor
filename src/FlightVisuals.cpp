#include "FlightVisuals.h"

#include <RE/B/BSModelDB.h>
#include <RE/M/Main.h>
#include <RE/N/NiCamera.h>
#include <RE/N/NiUpdateData.h>
#include <RE/S/SceneGraph.h>

namespace FlightArmor
{
	namespace
	{
		constexpr char kWindMesh[]{ "SkyrimVRFlightArmor\\Wind.nif" };
		constexpr char kWaveMesh[]{ "SkyrimVRFlightArmor\\Shockwave.nif" };

		RE::NiMatrix3 OrientEffect(const RE::NiPoint3& a_forward)
		{
			const RE::NiPoint3 up = std::abs(a_forward.z) > 0.95f ?
			                            RE::NiPoint3{ 0.0f, 1.0f, 0.0f } :
			                            RE::NiPoint3{ 0.0f, 0.0f, 1.0f };
			const auto right = a_forward.UnitCross(up);
			return RE::NiMatrix3{ right, a_forward, right.Cross(a_forward) }.Transpose();
		}

		const RE::NiAVObject* GetView(RE::PlayerCharacter& a_player)
		{
			if (const auto* vr = a_player.GetVRNodeData(); vr && vr->HmdNode) {
				return vr->HmdNode.get();
			}
			return RE::Main::WorldRootCamera();
		}
	}

	bool FlightVisuals::Model::Load(const char* a_path)
	{
		if (attempted) {
			return static_cast<bool>(node);
		}
		attempted = true;

		RE::NiPointer<RE::NiNode> model;
		const auto result = RE::BSModelDB::Demand(a_path, model, {});
		if (result != RE::BSResource::ErrorCode::kNone || !model) {
			logger::error("Flight visual mesh '{}' failed to load (resource error {}).",
				a_path, static_cast<int>(result));
			return false;
		}
		const RE::NiPointer<RE::NiObject> clone{ model->Clone() };
		if (!clone || clone.get() == model.get() || !clone->AsNode()) {
			logger::error("Flight visual mesh '{}' did not produce a scene node.", a_path);
			return false;
		}
		node.reset(clone->AsNode());
		return true;
	}

	void FlightVisuals::Model::Place(RE::NiNode& a_parent, const RE::NiTransform& a_worldPose)
	{
		node->local = a_parent.world.Invert() * a_worldPose;
		if (node->parent != &a_parent) {
			Detach();
			a_parent.AttachChild(node.get(), true);
		}

		// These models contain only geometry. Update their world transforms for both eyes.
		RE::NiUpdateData update{};
		update.flags.set(RE::NiUpdateData::Flag::kDirty, RE::NiUpdateData::Flag::kDisableCollision);
		node->Update(update);
	}

	void FlightVisuals::Model::Detach()
	{
		if (node && node->parent) {
			node->parent->DetachChild(node.get());
		}
	}

	void FlightVisuals::StartSonicBoom(const RE::NiPoint3& a_direction)
	{
		sonic_.direction = a_direction;
		sonic_.time = 0.0f;
		sonic_.active = true;
	}

	void FlightVisuals::StartImpact(const RE::NiPoint3& a_position, const RE::NiPoint3& a_normal)
	{
		impact_.position = a_position;
		impact_.direction = a_normal;
		impact_.time = 0.0f;
		impact_.active = true;
	}

	void FlightVisuals::DrawBurst(
		Burst& a_burst, RE::NiNode& a_root, const RE::NiPoint3& a_eye, bool a_sonicBoom, float a_dt)
	{
		constexpr float duration = 0.52f;
		if (!a_burst.active) {
			return;
		}
		if (a_burst.time >= duration || !a_burst.model.Load(kWaveMesh)) {
			a_burst.model.Detach();
			a_burst.active = false;
			return;
		}
		const float t = a_burst.time / duration;
		const float expansion = 1.0f - (1.0f - t) * (1.0f - t);
		RE::NiTransform pose;
		pose.rotate = OrientEffect(a_burst.direction);
		pose.translate = a_sonicBoom ?
		                     a_eye + a_burst.direction * (135.0f + 155.0f * expansion) :
		                     a_burst.position + a_burst.direction * (24.0f + 78.0f * expansion);
		pose.scale = 0.56f + (a_sonicBoom ? 1.38f : 1.92f) * expansion;
		a_burst.model.Place(a_root, pose);
		if (a_burst.time == 0.0f) {
			logger::info("Flight {} visual attached to world scene.", a_sonicBoom ? "sonic boom" : "impact");
		}
		a_burst.time += a_dt;
	}

	void FlightVisuals::Update(RE::PlayerCharacter& a_player, float a_windStrength, bool a_boosting, float a_dt)
	{
		auto* root = RE::Main::WorldRootNode();
		const auto* view = GetView(a_player);
		if (!root || !view) {
			Reset();
			return;
		}

		const auto eye = view->world.translate;
		if (a_windStrength > 0.0f) {
			// Two staggered passes keep the streaks flowing past the player in world space.
			windPhase_ = std::fmod(windPhase_ + a_dt * (1.45f + a_windStrength * 2.1f), 1.0f);
			bool drawn = false;
			for (std::size_t i = 0; i < wind_.size(); ++i) {
				auto& layer = wind_[i];
				if (!layer.Load(kWindMesh)) {
					continue;
				}
				const float phase = std::fmod(windPhase_ + 0.5f * static_cast<float>(i), 1.0f);
				RE::NiTransform pose;
				pose.rotate = view->world.rotate;
				pose.translate = eye + pose.rotate * RE::NiPoint3{ 0.0f, 236.0f - 146.0f * phase, 0.0f };
				pose.scale = (a_boosting ? 1.15f : 1.0f) * (0.82f + phase * 0.18f);
				layer.Place(*root, pose);
				drawn = true;
			}
			if (drawn && !windVisible_) {
				logger::info("Flight x5 wind attached to world scene.");
			}
			windVisible_ = drawn;
		} else if (windVisible_) {
			for (auto& layer : wind_) {
				layer.Detach();
			}
			windVisible_ = false;
		}

		DrawBurst(sonic_, *root, eye, true, a_dt);
		DrawBurst(impact_, *root, eye, false, a_dt);
	}

	void FlightVisuals::Reset()
	{
		for (auto& layer : wind_) {
			layer.Detach();
		}
		sonic_.model.Detach();
		impact_.model.Detach();
		sonic_.active = false;
		impact_.active = false;
		windVisible_ = false;
		windPhase_ = 0.0f;
	}
}
