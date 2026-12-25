#include "Config.h"

namespace FlightArmor
{
	namespace
	{
		std::string Trim(std::string_view a_sv)
		{
			std::size_t start = 0;
			while (start < a_sv.size() && std::isspace(static_cast<unsigned char>(a_sv[start]))) {
				++start;
			}
			std::size_t end = a_sv.size();
			while (end > start && std::isspace(static_cast<unsigned char>(a_sv[end - 1]))) {
				--end;
			}
			return std::string{ a_sv.substr(start, end - start) };
		}

		std::string ToLower(std::string_view a_sv)
		{
			std::string out;
			out.reserve(a_sv.size());
			for (char ch : a_sv) {
				out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
			}
			return out;
		}

		bool ParseBool(std::string_view a_val, bool a_fallback)
		{
			const auto lower = ToLower(Trim(a_val));
			if (lower == "true" || lower == "1" || lower == "yes" || lower == "on") {
				return true;
			}
			if (lower == "false" || lower == "0" || lower == "no" || lower == "off") {
				return false;
			}
			return a_fallback;
		}

		float ParseFloat(std::string_view a_val, float a_fallback, float a_min, float a_max)
		{
			try {
				const float parsed = std::stof(Trim(a_val));
				if (!std::isfinite(parsed)) {
					return a_fallback;
				}
				return std::clamp(parsed, a_min, a_max);
			} catch (...) {
				return a_fallback;
			}
		}
	}

	Config& Config::Get()
	{
		static Config instance;
		return instance;
	}

	void Config::LoadFromFile(const std::filesystem::path& a_path)
	{
		std::ifstream file(a_path);
		if (!file.is_open()) {
			logger::info("Config file '{}' not found; using built-in defaults.", a_path.string());
			return;
		}

		std::string line;
		while (std::getline(file, line)) {
			// Strip inline comments starting with ';' or '#'
			if (const auto commentPos = line.find_first_of(";#"); commentPos != std::string::npos) {
				line.resize(commentPos);
			}

			const auto trimmed = Trim(line);
			if (trimmed.empty() || trimmed.front() == '[') {
				continue;
			}

			const auto eqPos = trimmed.find('=');
			if (eqPos == std::string::npos) {
				continue;
			}

			const auto key = ToLower(Trim(std::string_view{ trimmed }.substr(0, eqPos)));
			const auto val = Trim(std::string_view{ trimmed }.substr(eqPos + 1));

			if (key == "bautograntitems") {
				autoGrantItems = ParseBool(val, autoGrantItems);
			} else if (key == "fbasespeed") {
				baseSpeed = ParseFloat(val, baseSpeed, 0.5f, 100.0f);
			} else if (key == "ffastringmultiplier") {
				fastRingMultiplier = ParseFloat(val, fastRingMultiplier, 0.5f, 20.0f);
			} else if (key == "fcrouchspeedmultiplier") {
				crouchSpeedMultiplier = ParseFloat(val, crouchSpeedMultiplier, 0.05f, 2.0f);
			} else if (key == "fsprintspeedmultiplier") {
				sprintSpeedMultiplier = ParseFloat(val, sprintSpeedMultiplier, 1.0f, 10.0f);
			} else if (key == "fboosteffectsvolume") {
				boostEffectsVolume = ParseFloat(val, boostEffectsVolume, 0.0f, 1.0f);
			} else if (key == "bspeedvisuals") {
				speedVisuals = ParseBool(val, speedVisuals);
			} else if (key == "bimpactdamage") {
				impactDamage = ParseBool(val, impactDamage);
			} else if (key == "fsprintstaminadrainpersec") {
				sprintStaminaDrainPerSec = ParseFloat(val, sprintStaminaDrainPerSec, 0.0f, 200.0f);
			} else if (key == "fsprintminstaminatostart") {
				sprintMinStaminaToStart = ParseFloat(val, sprintMinStaminaToStart, 0.0f, 200.0f);
			} else if (key == "finputdeadzone") {
				inputDeadzone = ParseFloat(val, inputDeadzone, 0.0f, 0.5f);
			} else if (key == "faccelerationsmoothing") {
				accelerationSmoothing = ParseFloat(val, accelerationSmoothing, 1.0f, 60.0f);
			} else if (key == "fhoverdecelerationsmoothing") {
				hoverDecelerationSmoothing = ParseFloat(val, hoverDecelerationSmoothing, 1.0f, 60.0f);
			} else if (key == "bdebuglogging") {
				debugLogging = ParseBool(val, debugLogging);
			}
		}

		logger::info(
			"Loaded config from '{}': baseSpeed={:.2f}, fastMult={:.2f}, crouchMult={:.2f}, sprintMult={:.2f}, sprintDrain={:.1f}/s, autoGrant={}, speedVisuals={}, impactDamage={}, boostEffectsVolume={:.2f}",
			a_path.string(),
			baseSpeed,
			fastRingMultiplier,
			crouchSpeedMultiplier,
			sprintSpeedMultiplier,
			sprintStaminaDrainPerSec,
			autoGrantItems,
			speedVisuals,
			impactDamage,
			boostEffectsVolume);
	}
}
