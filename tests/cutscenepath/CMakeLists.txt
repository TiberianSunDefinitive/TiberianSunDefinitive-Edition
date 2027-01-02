add_executable(CutscenePathTest
    "${CMAKE_CURRENT_SOURCE_DIR}/cutscenepath_test.cpp"
    "${CMAKE_SOURCE_DIR}/code/cutscenepath.cpp"
    "${CMAKE_SOURCE_DIR}/code/updater/cutscene_pack.cpp"
)

target_compile_features(CutscenePathTest PRIVATE cxx_std_20)
target_compile_options(CutscenePathTest PRIVATE /W4 /utf-8)
target_compile_definitions(CutscenePathTest PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _CRT_SECURE_NO_WARNINGS
)

target_include_directories(CutscenePathTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_link_libraries(CutscenePathTest PRIVATE
    updater_core
    advapi32
)

set_target_properties(CutscenePathTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME cutscenepath COMMAND CutscenePathTest)
