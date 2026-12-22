#include "Config.h"
#include "FlightController.h"

#include <spdlog/sinks/basic_file_sink.h>

namespace
{
	void InitializeLogging()
	{
		auto path = logger::log_directory();
		if (!path) {
			return;
		}

		*path /= "SkyrimVRFlightArmor.log"sv;
		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path->string(), true);
		auto log = std::make_shared<spdlog::logger>("global log"s, std::move(sink));
		log->set_level(spdlog::level::info);
		log->flush_on(spdlog::level::info);

		spdlog::set_default_logger(std::move(log));
		spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v"s);
	}

	void OnSKSEMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		if (!a_msg) {
			return;
		}

		switch (a_msg->type) {
		case SKSE::MessagingInterface::kDataLoaded:
			FlightArmor::FlightController::Get().OnDataLoaded();
			break;
		case SKSE::MessagingInterface::kPreLoadGame:
			FlightArmor::FlightController::Get().OnPreLoadGame();
			break;
		case SKSE::MessagingInterface::kPostLoadGame:
		case SKSE::MessagingInterface::kNewGame:
			FlightArmor::FlightController::Get().OnPostLoadOrNewGame();
			break;
		default:
			break;
		}
	}
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);
	InitializeLogging();

	const auto* plugin = SKSE::PluginDeclaration::GetSingleton();
	logger::info(
		"{} v{} loading (runtime: {})...",
		plugin ? plugin->GetName() : "SkyrimVRFlightArmor"sv,
		plugin ? plugin->GetVersion().string() : "1.0.0"s,
		a_skse->RuntimeVersion().string());

	FlightArmor::Config::Get().LoadFromFile(
		std::filesystem::path{ "Data/SKSE/Plugins/SkyrimVRFlightArmor.ini" });

	FlightArmor::FlightController::Get().Install();

	if (const auto* messaging = SKSE::GetMessagingInterface()) {
		if (!messaging->RegisterListener(OnSKSEMessage)) {
			logger::error("Failed to register SKSE messaging listener.");
			return false;
		}
	}

	logger::info("SkyrimVRFlightArmor initialized successfully.");
	return true;
}
