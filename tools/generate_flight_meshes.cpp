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

	Mesh MakeWind(int seed)
	{
		Mesh mesh;
		constexpr int streaks = 12;
		constexpr int rows = 9;
		for (int streak = 0; streak < streaks; ++streak) {
			const auto start = static_cast<std::uint16_t>(mesh.vertices.size());
			const int n = streak + seed;
			const float angle = kTau * (streak + 0.35f * std::sin(n * 4.17f)) / streaks;
			const float radius = 72.0f + 9.0f * (n % 5);
			const float length = 78.0f + 13.0f * (n % 7);
			const float lead = 12.0f * (n % 6);
			for (int row = 0; row < rows; ++row) {
				const float t = static_cast<float>(row) / (rows - 1);
				const float turn = angle + 0.035f * std::sin(n * 2.35f) * t * t;
				const float radial = radius + 9.0f * t * t;
				const float along = lead - length * t;
				const float taper = std::max(0.0f, std::sin(0.5f * kTau * t));
				const float alpha = (0.24f + 0.045f * (n % 4)) * taper;
				for (int edge = -1; edge <= 1; ++edge) {
					const float width = edge * (1.6f + 0.55f * (n % 3)) * (0.25f + 0.75f * taper);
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

	Mesh MakeShockwave(bool pressure)
	{
		Mesh mesh;
		constexpr int segments = 96;
		constexpr std::array widths{ 0.0f, 10.0f, 25.0f, 34.0f, 45.0f, 51.0f, 57.0f, 68.0f };
		constexpr std::array opacity{ 0.0f, 0.22f, 0.38f, 0.26f, 0.58f, 0.93f, 0.45f, 0.0f };
		for (int segment = 0; segment <= segments; ++segment) {
			const float angle = kTau * (segment % segments) / segments;
			const float ripple = std::sin(7.0f * angle) * 2.5f + std::cos(13.0f * angle) * 1.8f;
			const float brightness = 0.69f + 0.21f * std::cos(5.0f * angle) + 0.10f * std::sin(11.0f * angle);
			for (std::size_t band = 0; band < widths.size(); ++band) {
				const float radius = (pressure ? 2.0f : 39.0f) + widths[band] + ripple * (pressure ? 0.3f : 1.0f);
				mesh.AddVertex(
					{ std::cos(angle) * radius, pressure ? 0.0f : 19.0f - widths[band] * 0.67f, std::sin(angle) * radius },
					{ static_cast<float>(segment) / segments, widths[band] / widths.back() },
					brightness * opacity[band]);
			}
		}
		mesh.AddGrid(0, segments + 1, static_cast<std::uint16_t>(widths.size()));
		return mesh;
	}

	Mesh MakeImpact()
	{
		Mesh mesh;
		// Local +Y faces out of the struck surface. Keep the spray shallow so
		// it expands along the wall even with the player's capsule up against it.
		for (int i = 0; i < 112; ++i) {
			const bool dust = i < 40;
			const float angle = i * 2.399963f;
			const float x = std::cos(angle);
			const float z = std::sin(angle);
			const float radius = 12.0f + (i * 37 % 83);
			const float spread = dust ? 19.0f + i % 13 : 0.6f + 0.52f * (i % 4);
			const float length = dust ? spread : 3.0f + (i % 12);
			const float depth = 0.4f + 0.53f * (i % 8);
			const float opacity = dust ? 0.19f : 0.76f;
			const auto start = static_cast<std::uint16_t>(mesh.vertices.size());
			for (int row = -1; row <= 1; ++row) {
				for (int col = -1; col <= 1; ++col) {
					const float along = radius + row * length;
					mesh.AddVertex({ x * along - z * col * spread, depth, z * along + x * col * spread },
						{ 0.5f * (col + 1), 0.5f * (row + 1) }, (row == 0 && col == 0) ? opacity : 0.0f);
					auto& color = mesh.colors.back();
					if (dust || i % 3) {
						color.r = 0.87f;
						color.g = 0.76f;
						color.b = 0.63f;
					} else {
						color.r = color.g = color.b = 0.21f;
					}
				}
			}
			mesh.AddGrid(start, 3, 3);
		}
		return mesh;
	}

	void WriteMesh(const std::filesystem::path& path, const Mesh& mesh, bool depthTest = true)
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
		shader->SetEmissiveColor({ 0.85f, 0.90f, 0.94f, 1.0f });
		shader->SetEmissiveMultiple(0.52f);
		shader->SetSpecularStrength(0.0f);
		shader->shaderFlags1 = SLSF1_VERTEX_ALPHA | SLSF1_OWN_EMIT;
		if (depthTest) {
			shader->shaderFlags1 |= SLSF1_ZBUFFER_TEST;
		}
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
	const auto meshes = data / "Meshes/SkyrimVRFlightArmor";
	WriteMesh(meshes / "Wind.nif", MakeWind(0));
	WriteMesh(meshes / "WindB.nif", MakeWind(17));
	WriteMesh(meshes / "Shockwave.nif", MakeShockwave(false));
	WriteMesh(meshes / "Impact.nif", MakeImpact());
	// Only the brief close-contact pressure cue bypasses scene depth.
	WriteMesh(meshes / "Pressure.nif", MakeShockwave(true), false);
	WriteTexture(data / "Textures/SkyrimVRFlightArmor/White.dds", 0xFFFF);
	WriteTexture(data / "Textures/SkyrimVRFlightArmor/FlatNormal.dds", 0x841F);
}
