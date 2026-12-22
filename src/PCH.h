#pragma once

#ifndef NOMINMAX
#	define NOMINMAX
#endif

#include <SKSE/Impl/PCH.h>
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>

#ifdef min
#	undef min
#endif
#ifdef max
#	undef max
#endif

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>

using namespace std::literals;

namespace logger = SKSE::log;
