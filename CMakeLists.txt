cmake_minimum_required(VERSION 3.21)

project(
	SkyrimVRFlightArmor
	VERSION 1.2.1
	LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(COMMONLIB_DIR "${CMAKE_CURRENT_SOURCE_DIR}/extern/CommonLibSSE-NG" CACHE PATH "Path to CommonLibSSE-NG source tree")
if(NOT EXISTS "${COMMONLIB_DIR}/CMakeLists.txt")
	message(FATAL_ERROR "CommonLibSSE-NG not found at '${COMMONLIB_DIR}'. Checkout alandtse/CommonLibSSE-NG v22.2.0 there.")
endif()

# Match CommonLibSSE-NG prebuilt bundle ABI (all three runtimes enabled so the prebuilt static lib links in seconds).
set(ENABLE_SKYRIM_SE ON CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_AE ON CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_VR ON CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)

add_subdirectory("${COMMONLIB_DIR}" commonlib)

# Isolate XAudio2 from CommonLib's Windows 7 target definitions.
add_library(FlightAudio OBJECT src/FlightAudio.cpp src/FlightAudio.h)
target_compile_definitions(FlightAudio PRIVATE NOMINMAX WINVER=0x0A00 _WIN32_WINNT=0x0A00)

add_commonlibsse_plugin(
	${PROJECT_NAME}
	AUTHOR "GKL07"
	NAME "${PROJECT_NAME}"
	VERSION ${PROJECT_VERSION}
	SOURCES
		src/Config.cpp
		src/Config.h
		src/FlightController.cpp
		src/FlightController.h
		src/FlightEffects.cpp
		src/FlightEffects.h
		src/FlightVisuals.cpp
		src/FlightVisuals.h
		src/main.cpp
)

target_link_libraries(${PROJECT_NAME} PRIVATE FlightAudio xaudio2)

target_include_directories(
	${PROJECT_NAME}
	PRIVATE
		"${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_precompile_headers(
	${PROJECT_NAME}
	PRIVATE
		"${CMAKE_CURRENT_SOURCE_DIR}/src/PCH.h"
)

if(MSVC)
	target_compile_options(
		${PROJECT_NAME}
		PRIVATE
			/W4
			/permissive-
			/Zc:preprocessor
	)
endif()
