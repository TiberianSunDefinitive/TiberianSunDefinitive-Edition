add_executable(SkirmishSoloTest
    "${CMAKE_CURRENT_SOURCE_DIR}/skirmishsolotest.cpp"
)

target_compile_features(SkirmishSoloTest PRIVATE cxx_std_20)

target_compile_definitions(SkirmishSoloTest PRIVATE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)

target_include_directories(SkirmishSoloTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SkirmishSoloTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME skirmishsolo COMMAND SkirmishSoloTest)
