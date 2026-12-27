add_executable(GrowthLightTest
    "${CMAKE_CURRENT_SOURCE_DIR}/growthlight_test.cpp"
)

target_compile_features(GrowthLightTest PRIVATE cxx_std_20)

target_include_directories(GrowthLightTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(GrowthLightTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME growthlight COMMAND GrowthLightTest)
