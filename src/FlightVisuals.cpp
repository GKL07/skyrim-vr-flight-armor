#include "FlightVisuals.h"

#include <RE/B/BSModelDB.h>
#include <RE/B/BSVisit.h>
#include <RE/M/Main.h>
#include <RE/N/NiCamera.h>
#include <RE/N/NiUpdateData.h>
#include <RE/T/TESObjectCELL.h>

namespace FlightArmor
{
	namespace
	{
		constexpr std::array kWindMeshes{ "SkyrimVRFlightArmor\\Wind.nif", "SkyrimVRFlightArmor\\WindB.nif" };
		constexpr char kImpactMesh[]{ "SkyrimVRFlightArmor\\Impact.nif" };
		constexpr char kPressureMesh[]{ "SkyrimVRFlightArmor\\Pressure.nif" };
		constexpr char kWaveMesh[]{ "SkyrimVRFlightArmor\\Shockwave.nif" };

		float SmoothStep(float a_t)
		{
			const float t = std::clamp(a_t, 0.0f, 1.0f);
			return t * t * (3.0f - 2.0f * t);
		}

		float BurstAlpha(float a_t)
		{
			return SmoothStep(a_t / 0.08f) * SmoothStep((1.0f - a_t) / 0.84f);
		}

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

		RE::NiNode* GetCellRoot(RE::PlayerCharacter& a_player)
		{
			if (auto* cell = a_player.GetParentCell()) {
				if (const auto* loaded = cell->GetRuntimeData().loadedData; loaded && loaded->cell3D) {
					return loaded->cell3D.get();
				}
			}
			const auto* playerModel = a_player.Get3D(false);
			return playerModel ? playerModel->parent : nullptr;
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
		unsigned shapes = 0;
		unsigned bufferedShapes = 0;
		if (auto* skipOcclusion = node->GetVRSkipOcclusionCulling()) {
			*skipOcclusion = true;
		}
		RE::BSVisit::TraverseScenegraphGeometries(node.get(), [&](RE::BSGeometry* a_shape) {
			++shapes;
			if (a_shape->GetGeometryRuntimeData().rendererData) {
				++bufferedShapes;
			}
			if (auto* skipOcclusion = a_shape->GetVRSkipOcclusionCulling()) {
				// Transient flight geometry has no persistent VR occlusion proxy.
				// The material still depth-tests against world geometry.
				*skipOcclusion = true;
			}
			return RE::BSVisit::BSVisitControl::kContinue;
		});
		logger::info("Flight mesh '{}' loaded (geometry={}, render buffers={}).", a_path, shapes, bufferedShapes);
		return true;
	}

	void FlightVisuals::Model::Place(RE::NiNode& a_parent, const RE::NiTransform& a_worldPose, float a_alpha)
	{
		node->UpdateMaterialAlpha(a_alpha, false);
		node->local = a_parent.world.Invert() * a_worldPose;
		const bool needsAttach = node->parent != &a_parent;
		if (needsAttach) {
			Detach();
			a_parent.AttachChild(node.get(), true);
			node->CullNode(false);
		}

		// These models contain only geometry. Update their world transforms for both eyes.
		RE::NiUpdateData update{};
		update.flags.set(RE::NiUpdateData::Flag::kDirty, RE::NiUpdateData::Flag::kDisableCollision);
		node->Update(update);
		if (needsAttach) {
			a_parent.UpdateWorldBound();
		}
	}

	void FlightVisuals::Model::Detach()
	{
		if (node && node->parent) {
			node->parent->DetachChild(node.get());
		}
	}

	void FlightVisuals::StartSonicBoom(const RE::NiPoint3& a_position, const RE::NiPoint3& a_direction)
	{
		sonic_.position = a_position;
		sonic_.direction = a_direction;
		sonic_.time = 0.0f;
		sonic_.active = true;
	}

	void FlightVisuals::StartImpact(
		const RE::NiPoint3& a_position, const RE::NiPoint3& a_normal)
	{
		impact_.position = a_position;
		impact_.direction = a_normal;
		impact_.time = 0.0f;
		impact_.active = true;
	}

	void FlightVisuals::DrawSonicBoom(RE::NiNode& a_root, float a_dt)
	{
		if (!sonic_.active) {
			return;
		}
		const float t = sonic_.time / 1.10f;
		if (t >= 1.0f || !sonic_.model.Load(kWaveMesh)) {
			sonic_.model.Detach();
			sonic_.active = false;
			return;
		}
		const float expansion = t * (2.0f - t);
		RE::NiTransform pose;
		pose.rotate = OrientEffect(sonic_.direction);
		pose.translate = sonic_.position;
		pose.scale = 0.56f + 3.1f * expansion;
		sonic_.model.Place(a_root, pose, 0.48f * BurstAlpha(t));
		sonic_.time += a_dt;
	}

	void FlightVisuals::DrawImpact(RE::NiNode& a_root, float a_dt)
	{
		if (!impact_.active) {
			return;
		}
		const float t = impact_.time / 0.90f;
		if (t >= 1.0f) {
			impact_.model.Detach();
			pressure_.Detach();
			impact_.active = false;
			return;
		}

		// Both layers spread along the struck surface, including sloped ground.
		const auto rotation = OrientEffect(impact_.direction);
		if (impact_.model.Load(kImpactMesh)) {
			RE::NiTransform dust;
			dust.rotate = rotation;
			dust.translate = impact_.position + impact_.direction * (3.0f + 36.0f * t * (1.0f - t));
			dust.translate.z -= 18.0f * t * t * (1.0f - std::abs(impact_.direction.z));
			dust.scale = 0.09f + 1.65f * t * (2.0f - t);
			impact_.model.Place(a_root, dust, BurstAlpha(t));
		}
		const float pulse = impact_.time / 0.66f;
		if (pulse < 1.0f && pressure_.Load(kPressureMesh)) {
			RE::NiTransform wave;
			wave.rotate = rotation;
			wave.translate = impact_.position + impact_.direction * 4.0f;
			wave.scale = 0.16f + 4.5f * pulse * (2.0f - pulse);
			pressure_.Place(a_root, wave, 0.54f * BurstAlpha(pulse));
		} else {
			pressure_.Detach();
		}
		impact_.time += a_dt;
	}

	void FlightVisuals::Update(RE::PlayerCharacter& a_player, float a_windStrength, float a_dt)
	{
		auto* root = GetCellRoot(a_player);
		const auto* view = GetView(a_player);
		if (!root || !view) {
			Reset();
			return;
		}

		const auto playerCenter = a_player.GetPosition() + RE::NiPoint3{ 0.0f, 0.0f, 105.0f };
		const auto eye = (view->world.translate - playerCenter).SqrLength() < 480.0f * 480.0f ?
		                     view->world.translate : playerCenter;
		const float rate = a_windStrength > windStrength_ ? 10.0f : 14.0f;
		windStrength_ += (a_windStrength - windStrength_) * (1.0f - std::exp(-rate * a_dt));
		if (windStrength_ > 0.02f) {
			// The two passes fade through each other before either one wraps.
			windPhase_ = std::fmod(windPhase_ + a_dt * (0.75f + windStrength_ * 1.65f), 1.0f);
			bool drawn = false;
			for (std::size_t i = 0; i < wind_.size(); ++i) {
				auto& layer = wind_[i];
				if (!layer.Load(kWindMeshes[i])) {
					continue;
				}
				const float phase = std::fmod(windPhase_ + 0.5f * static_cast<float>(i), 1.0f);
				RE::NiTransform pose;
				pose.rotate = view->world.rotate;
				pose.translate = eye + pose.rotate * RE::NiPoint3{ 0.0f, 212.0f - 192.0f * phase, 0.0f };
				const float fade = SmoothStep(phase * 2.0f) * SmoothStep((1.0f - phase) * 2.0f);
				layer.Place(*root, pose, fade * 0.61f * windStrength_);
				drawn = true;
			}
			if (drawn && !windVisible_) {
				logger::info("Flight x5 wind attached to cell scene (eye offset {:.0f} units).",
					(eye - playerCenter).Length());
			}
			windVisible_ = drawn;
		} else if (windVisible_) {
			for (auto& layer : wind_) {
				layer.Detach();
			}
			windVisible_ = false;
		}

		DrawSonicBoom(*root, a_dt);
		DrawImpact(*root, a_dt);
	}

	void FlightVisuals::Reset()
	{
		for (auto& layer : wind_) {
			layer.Detach();
		}
		sonic_.model.Detach();
		impact_.model.Detach();
		pressure_.Detach();
		sonic_.active = false;
		impact_.active = false;
		windVisible_ = false;
		windPhase_ = 0.0f;
		windStrength_ = 0.0f;
	}
}
