add_executable(WeatherCycleTest
    "${CMAKE_CURRENT_SOURCE_DIR}/weathercycle_test.cpp"
)

target_compile_features(WeatherCycleTest PRIVATE cxx_std_20)

target_include_directories(WeatherCycleTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(WeatherCycleTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME weathercycle COMMAND WeatherCycleTest)
