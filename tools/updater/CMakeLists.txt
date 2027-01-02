# TSDE Incremental Updater Core Library, Standalone Updater, and Patch Packer CLI

add_library(updater_core STATIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src/json_lite.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/crypto.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/version.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/path_safety.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/tspd.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/http_client.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/manifest.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/install_env.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/updater_engine.cpp"
)

target_compile_features(updater_core PUBLIC cxx_std_20)
target_compile_options(updater_core PRIVATE /W4 /utf-8)
target_compile_definitions(updater_core PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    UNICODE
    _UNICODE
    _CRT_SECURE_NO_WARNINGS
)

target_include_directories(updater_core
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(updater_core PUBLIC
    zstd
    monocypher
    bcrypt
    winhttp
    advapi32
    shell32
    psapi
)

set_target_properties(updater_core PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
)

# Standalone native updater executable (CLI + Win32 progress/confirmation UI)
add_executable(TSDE-Updater
    "${CMAKE_CURRENT_SOURCE_DIR}/src/updater_main.cpp"
)

target_compile_features(TSDE-Updater PRIVATE cxx_std_20)
target_compile_options(TSDE-Updater PRIVATE /W4 /utf-8)
target_compile_definitions(TSDE-Updater PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    UNICODE
    _UNICODE
    _CRT_SECURE_NO_WARNINGS
)
target_include_directories(TSDE-Updater PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(TSDE-Updater PRIVATE
    updater_core
    user32
    gdi32
    comctl32
    ole32
)
set_target_properties(TSDE-Updater PROPERTIES
    OUTPUT_NAME "TSDE-Updater"
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

# Patch packing & signing CLI tool
add_executable(tsde-patchpack
    "${CMAKE_CURRENT_SOURCE_DIR}/src/patchpack_main.cpp"
)

target_compile_features(tsde-patchpack PRIVATE cxx_std_20)
target_compile_options(tsde-patchpack PRIVATE /W4 /utf-8)
target_compile_definitions(tsde-patchpack PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    UNICODE
    _UNICODE
    _CRT_SECURE_NO_WARNINGS
)
target_include_directories(tsde-patchpack PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(tsde-patchpack PRIVATE updater_core)
set_target_properties(tsde-patchpack PROPERTIES
    OUTPUT_NAME "tsde-patchpack"
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

# Unit tests
add_executable(UpdaterCoreTest
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/updater_core_test.cpp"
)

target_compile_features(UpdaterCoreTest PRIVATE cxx_std_20)
target_compile_options(UpdaterCoreTest PRIVATE /W4 /utf-8)
target_compile_definitions(UpdaterCoreTest PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    UNICODE
    _UNICODE
    _CRT_SECURE_NO_WARNINGS
)
target_include_directories(UpdaterCoreTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(UpdaterCoreTest PRIVATE updater_core)
set_target_properties(UpdaterCoreTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME updater_core COMMAND UpdaterCoreTest)
