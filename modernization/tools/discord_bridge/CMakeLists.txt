# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.20)
project(discord_bridge LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(DISCORD_SDK_DIR "$ENV{DISCORD_SDK_DIR}" CACHE PATH "Path to the Discord Social SDK (or set DISCORD_SDK_DIR env var)")
if(NOT DISCORD_SDK_DIR OR NOT EXISTS "${DISCORD_SDK_DIR}/include/discordpp.h")
    message(FATAL_ERROR "Discord Social SDK not found. Pass -DDISCORD_SDK_DIR=<path> or set the DISCORD_SDK_DIR environment variable (expected include/discordpp.h).")
endif()

set(DISCORD_SDK_LIB_RELEASE "${DISCORD_SDK_DIR}/lib/release/discord_partner_sdk.lib")
set(DISCORD_SDK_LIB_DEBUG "${DISCORD_SDK_DIR}/lib/debug/discord_partner_sdk.lib")
set(DISCORD_SDK_DLL_RELEASE "${DISCORD_SDK_DIR}/bin/release/discord_partner_sdk.dll")
set(DISCORD_SDK_DLL_DEBUG "${DISCORD_SDK_DIR}/bin/debug/discord_partner_sdk.dll")

add_executable(discord-bridge
    discord_bridge.cpp
)

set_target_properties(discord-bridge PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    WIN32_EXECUTABLE OFF
)

target_include_directories(discord-bridge PRIVATE
    "${DISCORD_SDK_DIR}/include"
)

target_compile_definitions(discord-bridge PRIVATE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    _CRT_SECURE_NO_WARNINGS
)

target_compile_options(discord-bridge PRIVATE
    /W4
    /EHsc
    /utf-8
)

target_link_libraries(discord-bridge PRIVATE
    $<$<CONFIG:Debug>:${DISCORD_SDK_LIB_DEBUG}>
    $<$<NOT:$<CONFIG:Debug>>:${DISCORD_SDK_LIB_RELEASE}>
    ws2_32
    shell32
    bcrypt
    crypt32
)

add_custom_command(TARGET discord-bridge POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<$<CONFIG:Debug>:${DISCORD_SDK_DLL_DEBUG}>
        $<$<NOT:$<CONFIG:Debug>>:${DISCORD_SDK_DLL_RELEASE}>
        $<TARGET_FILE_DIR:discord-bridge>
)
