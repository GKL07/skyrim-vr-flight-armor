// Generates the original flight effect assets. This tool uses nifly, which is
// needed only when editing the meshes. The MO2 build uses the checked-in assets.
// Built with ousnius/nifly at 108d7d6168aae5dbbc4bd7169b70fbdc8fa5f515.
#include <NifFile.hpp>

#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace
{
	using namespace nifly;

	constexpr float kTau = 6.28318530718f;
	constexpr auto kTexture = "textures\\SkyrimVRFlightArmor\\White.dds";

	struct Mesh
	{
		std::vector<Vector3> vertices;
		std::vector<Triangle> triangles;
		std::vector<Vector2> uv;
		std::vector<Color4> colors;

		void AddVertex(const Vector3& position, float opacity)
		{
			vertices.push_back(position);
			uv.emplace_back(0.5f, 0.5f);
			colors.emplace_back(0.80f, 0.93f, 1.0f, opacity);
		}

		void AddGrid(std::uint16_t start, std::uint16_t rows, std::uint16_t columns)
		{
			for (std::uint16_t row = 0; row + 1 < rows; ++row) {
				for (std::uint16_t column = 0; column + 1 < columns; ++column) {
					const auto a = static_cast<std::uint16_t>(start + row * columns + column);
					const auto b = static_cast<std::uint16_t>(a + 1);
					const auto c = static_cast<std::uint16_t>(a + columns);
					const auto d = static_cast<std::uint16_t>(c + 1);
					triangles.emplace_back(a, c, b);
					triangles.emplace_back(b, c, d);
				}
			}
		}
	};

	Mesh MakeWind()
	{
		Mesh mesh;
		constexpr int streaks = 18;
		constexpr int rows = 9;
		for (int streak = 0; streak < streaks; ++streak) {
			const auto start = static_cast<std::uint16_t>(mesh.vertices.size());
			const float angle = kTau * (streak + 0.37f * std::sin(streak * 3.1f)) / streaks;
			const float radius = 82.0f + 10.0f * (streak % 5);
			const float length = 156.0f + 19.0f * (streak % 7);
			const float lead = 25.0f + 16.0f * (streak % 6);
			for (int row = 0; row < rows; ++row) {
				const float t = static_cast<float>(row) / (rows - 1);
				const float turn = angle + 0.12f * t * t;
				const float radial = radius + 38.0f * t * t;
				const float along = lead - length * t;
				const float alpha = (0.52f + 0.06f * (streak % 4)) * std::max(0.0f, std::sin(0.5f * kTau * t));
				for (int edge = -1; edge <= 1; ++edge) {
					const float width = edge * (2.4f + (streak % 3)) * (0.3f + 0.7f * t);
					mesh.AddVertex(
						{ std::cos(turn) * radial - std::sin(turn) * width, along,
						  std::sin(turn) * radial + std::cos(turn) * width },
						edge == 0 ? alpha : 0.0f);
				}
			}
			mesh.AddGrid(start, rows, 3);
		}
		return mesh;
	}

	Mesh MakeShockwave()
	{
		Mesh mesh;
		constexpr int segments = 96;
		constexpr std::array widths{ 0.0f, 10.0f, 15.0f, 23.0f, 36.0f, 49.0f };
		constexpr std::array opacity{ 0.0f, 0.31f, 0.83f, 0.48f, 0.16f, 0.0f };
		for (int segment = 0; segment <= segments; ++segment) {
			const float angle = kTau * (segment % segments) / segments;
			const float ripple = std::sin(7.0f * angle) * 2.5f + std::cos(13.0f * angle) * 1.8f;
			const float brightness = 0.88f + 0.12f * std::cos(5.0f * angle);
			for (std::size_t band = 0; band < widths.size(); ++band) {
				const float radius = 73.0f + widths[band] + ripple;
				mesh.AddVertex(
					{ std::cos(angle) * radius, 19.0f - widths[band] * 0.67f, std::sin(angle) * radius },
					brightness * opacity[band]);
			}
		}
		mesh.AddGrid(0, segments + 1, static_cast<std::uint16_t>(widths.size()));
		return mesh;
	}

	void AddKey(NiAnimationKeyGroup<float>& keys, float time, float value)
	{
		NiAnimationKey<float> key;
		key.time = time;
		key.value = value;
		keys.AddKey(key);
	}

	void AnimateExpansion(NifFile& nif, NiShape& shape)
	{
		auto& blocks = nif.GetHeader();
		auto data = std::make_unique<NiTransformData>();
		data->scales.SetInterpolationType(LINEAR_KEY);
		AddKey(data->scales, 0.0f, 0.55f);
		AddKey(data->scales, 0.10f, 1.28f);
		AddKey(data->scales, 0.40f, 2.45f);

		auto interpolator = std::make_unique<NiTransformInterpolator>();
		interpolator->scale = 0.55f;
		interpolator->dataRef.index = blocks.AddBlock(std::move(data));
		auto controller = std::make_unique<NiTransformController>();
		controller->startTime = 0.0f;
		controller->stopTime = 0.40f;
		controller->targetRef.index = nif.GetBlockID(&shape);
		controller->interpolatorRef.index = blocks.AddBlock(std::move(interpolator));
		shape.controllerRef.index = blocks.AddBlock(std::move(controller));
	}

	void AnimateOpacity(NifFile& nif, BSEffectShaderProperty& shader, float duration)
	{
		auto& blocks = nif.GetHeader();
		auto data = std::make_unique<NiFloatData>();
		data->data.SetInterpolationType(LINEAR_KEY);
		AddKey(data->data, 0.0f, 0.0f);
		AddKey(data->data, duration * 0.10f, 1.0f);
		AddKey(data->data, duration * 0.42f, 0.72f);
		AddKey(data->data, duration, 0.0f);

		auto interpolator = std::make_unique<NiFloatInterpolator>();
		interpolator->dataRef.index = blocks.AddBlock(std::move(data));
		auto controller = std::make_unique<BSEffectShaderPropertyFloatController>();
		controller->startTime = 0.0f;
		controller->stopTime = duration;
		controller->typeOfControlledVariable = 5;  // Alpha transparency.
		controller->targetRef.index = nif.GetBlockID(&shader);
		controller->interpolatorRef.index = blocks.AddBlock(std::move(interpolator));
		shader.controllerRef.index = blocks.AddBlock(std::move(controller));
	}

	void WriteMesh(const std::filesystem::path& path, const Mesh& mesh, bool expand)
	{
		NifFile nif;
		nif.Create(NiVersion::getSSE());
		auto* shape = nif.CreateShapeFromData("Flight effect", &mesh.vertices, &mesh.triangles, &mesh.uv);
		nif.DeleteShader(shape);
		nif.SetColorsForShape(shape, mesh.colors);

		auto shader = std::make_unique<BSEffectShaderProperty>();
		shader->sourceTexture.get() = kTexture;
		shader->baseColor = { 1.0f, 1.0f, 1.0f, 1.0f };
		shader->shaderFlags1 = SLSF1_VERTEX_ALPHA | SLSF1_ZBUFFER_TEST;
		shader->shaderFlags2 = SLSF2_VERTEX_COLORS | SLSF2_DOUBLE_SIDED;
		auto* shaderPtr = shader.get();
		shape->ShaderPropertyRef()->index = nif.GetHeader().AddBlock(std::move(shader));
		auto alpha = std::make_unique<NiAlphaProperty>();
		alpha->flags = 1 | (6 << 1) | (7 << 5);  // Blend source alpha over the scene.
		nif.AssignAlphaProperty(shape, std::move(alpha));

		if (expand) {
			AnimateExpansion(nif, *shape);
		}
		AnimateOpacity(nif, *shaderPtr, expand ? 0.40f : 0.15f);
		std::filesystem::create_directories(path.parent_path());
		if (nif.Save(path) != 0) {
			throw std::runtime_error("Could not write " + path.string());
		}

		NifFile check;
		if (check.Load(path) != 0 || check.GetShapes().size() != 1 ||
		    !check.GetShapes().front()->HasVertexColors() ||
		    !dynamic_cast<BSEffectShaderProperty*>(check.GetShader(check.GetShapes().front()))) {
			throw std::runtime_error("Could not validate " + path.string());
		}
	}

	void WriteTexture(const std::filesystem::path& path)
	{
		// DDS header for a 4x4 uncompressed RGBA8 texture.
		std::array<std::uint32_t, 31> header{};
		header[0] = 124;
		header[1] = 0x100F;
		header[2] = header[3] = 4;
		header[4] = 16;
		header[18] = 32;
		header[19] = 0x41;
		header[21] = 32;
		header[22] = 0x000000FF;
		header[23] = 0x0000FF00;
		header[24] = 0x00FF0000;
		header[25] = 0xFF000000;
		header[26] = 0x1000;
		std::array<std::uint8_t, 64> pixels;
		pixels.fill(0xFF);

		std::filesystem::create_directories(path.parent_path());
		std::ofstream out(path, std::ios::binary);
		out.write("DDS ", 4);
		out.write(reinterpret_cast<const char*>(header.data()), sizeof(header));
		out.write(reinterpret_cast<const char*>(pixels.data()), sizeof(pixels));
		if (!out) {
			throw std::runtime_error("Could not write " + path.string());
		}
	}
}

int main(int argc, char** argv)
{
	if (argc != 2) {
		std::cerr << "Usage: generate_flight_meshes DATA_DIRECTORY\n";
		return 2;
	}
	const std::filesystem::path data = argv[1];
	WriteMesh(data / "Meshes/SkyrimVRFlightArmor/Wind.nif", MakeWind(), false);
	WriteMesh(data / "Meshes/SkyrimVRFlightArmor/Shockwave.nif", MakeShockwave(), true);
	WriteTexture(data / "Textures/SkyrimVRFlightArmor/White.dds");
}
