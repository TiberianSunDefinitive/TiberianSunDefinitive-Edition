add_executable(WeatherForecastTest
    "${CMAKE_CURRENT_SOURCE_DIR}/weatherforecasttest.cpp"
)

target_compile_features(WeatherForecastTest PRIVATE cxx_std_20)

target_include_directories(WeatherForecastTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(WeatherForecastTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME weatherforecast COMMAND WeatherForecastTest)
