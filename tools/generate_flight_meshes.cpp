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
	constexpr auto kNormal = "textures\\SkyrimVRFlightArmor\\FlatNormal.dds";

	struct Mesh
	{
		std::vector<Vector3> vertices;
		std::vector<Triangle> triangles;
		std::vector<Vector2> uv;
		std::vector<Color4> colors;

		void AddVertex(const Vector3& position, const Vector2& texcoord, float opacity)
		{
			vertices.push_back(position);
			uv.push_back(texcoord);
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
			const float radius = 52.0f + 8.0f * (streak % 5);
			const float length = 156.0f + 19.0f * (streak % 7);
			const float lead = 25.0f + 16.0f * (streak % 6);
			for (int row = 0; row < rows; ++row) {
				const float t = static_cast<float>(row) / (rows - 1);
				const float turn = angle + 0.12f * t * t;
				const float radial = radius + 38.0f * t * t;
				const float along = lead - length * t;
				const float alpha = (0.68f + 0.075f * (streak % 4)) * std::max(0.0f, std::sin(0.5f * kTau * t));
				for (int edge = -1; edge <= 1; ++edge) {
					const float width = edge * (4.5f + (streak % 3)) * (0.3f + 0.7f * t);
					mesh.AddVertex(
						{ std::cos(turn) * radial - std::sin(turn) * width, along,
						  std::sin(turn) * radial + std::cos(turn) * width },
						{ 0.5f * (edge + 1), t },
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
		constexpr std::array widths{ 0.0f, 10.0f, 25.0f, 34.0f, 45.0f, 51.0f, 57.0f, 68.0f };
		constexpr std::array opacity{ 0.0f, 0.22f, 0.38f, 0.26f, 0.58f, 0.93f, 0.45f, 0.0f };
		for (int segment = 0; segment <= segments; ++segment) {
			const float angle = kTau * (segment % segments) / segments;
			const float ripple = std::sin(7.0f * angle) * 2.5f + std::cos(13.0f * angle) * 1.8f;
			const float brightness = 0.88f + 0.12f * std::cos(5.0f * angle);
			for (std::size_t band = 0; band < widths.size(); ++band) {
				const float radius = 39.0f + widths[band] + ripple;
				mesh.AddVertex(
					{ std::cos(angle) * radius, 19.0f - widths[band] * 0.67f, std::sin(angle) * radius },
					{ static_cast<float>(segment) / segments, widths[band] / widths.back() },
					brightness * opacity[band]);
			}
		}
		mesh.AddGrid(0, segments + 1, static_cast<std::uint16_t>(widths.size()));
		return mesh;
	}

	void WriteMesh(const std::filesystem::path& path, const Mesh& mesh)
	{
		NifFile nif;
		nif.Create(NiVersion::getSSE());
		auto* shape = nif.CreateShapeFromData("Flight effect", &mesh.vertices, &mesh.triangles, &mesh.uv);
		nif.CalcNormalsForShape(shape, true);
		nif.CalcTangentsForShape(shape);
		nif.SetColorsForShape(shape, mesh.colors);

		auto* shader = dynamic_cast<BSLightingShaderProperty*>(nif.GetShader(shape));
		if (!shader) {
			throw std::runtime_error("Mesh has no lighting material");
		}
		std::string diffuse(kTexture);
		std::string normal(kNormal);
		nif.SetTextureSlot(shape, diffuse, 0);
		nif.SetTextureSlot(shape, normal, 1);
		shader->SetEmissiveColor({ 0.65f, 0.82f, 1.0f, 1.0f });
		shader->SetEmissiveMultiple(0.9f);
		shader->SetSpecularStrength(0.0f);
		shader->shaderFlags1 = SLSF1_VERTEX_ALPHA | SLSF1_ZBUFFER_TEST | SLSF1_OWN_EMIT;
		shader->shaderFlags2 = SLSF2_VERTEX_COLORS | SLSF2_DOUBLE_SIDED;
		auto alpha = std::make_unique<NiAlphaProperty>();
		alpha->flags = 1 | (6 << 1) | (7 << 5);  // Blend source alpha over the scene.
		nif.AssignAlphaProperty(shape, std::move(alpha));

		std::filesystem::create_directories(path.parent_path());
		if (nif.Save(path) != 0) {
			throw std::runtime_error("Could not write " + path.string());
		}

		NifFile check;
		if (check.Load(path) != 0 || check.GetShapes().size() != 1) {
			throw std::runtime_error("Could not validate " + path.string());
		}
		auto* verified = check.GetShapes().front();
		if (!verified->HasVertexColors() || !verified->HasNormals() || !verified->HasTangents() ||
		    !check.GetAlphaProperty(verified) || !dynamic_cast<BSLightingShaderProperty*>(check.GetShader(verified))) {
			throw std::runtime_error("Mesh is missing vertex data or a transparent material: " + path.string());
		}
	}

	void WriteTexture(const std::filesystem::path& path, std::uint16_t rgb565)
	{
		// One opaque BC3 (DXT5) block, compatible with Skyrim VR's DirectX loader.
		std::array<std::uint32_t, 31> header{};
		header[0] = 124;
		header[1] = 0x81007;
		header[2] = header[3] = 4;
		header[4] = 16;
		header[18] = 32;
		header[19] = 4;
		header[20] = 0x35545844;  // DXT5
		header[26] = 0x1000;
		std::array<std::uint8_t, 16> block{};
		block[0] = block[1] = 0xFF;
		block[8] = block[10] = static_cast<std::uint8_t>(rgb565);
		block[9] = block[11] = static_cast<std::uint8_t>(rgb565 >> 8);

		std::filesystem::create_directories(path.parent_path());
		std::ofstream out(path, std::ios::binary);
		out.write("DDS ", 4);
		out.write(reinterpret_cast<const char*>(header.data()), sizeof(header));
		out.write(reinterpret_cast<const char*>(block.data()), sizeof(block));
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
	WriteMesh(data / "Meshes/SkyrimVRFlightArmor/Wind.nif", MakeWind());
	WriteMesh(data / "Meshes/SkyrimVRFlightArmor/Shockwave.nif", MakeShockwave());
	WriteTexture(data / "Textures/SkyrimVRFlightArmor/White.dds", 0xFFFF);
	WriteTexture(data / "Textures/SkyrimVRFlightArmor/FlatNormal.dds", 0x841F);
}
