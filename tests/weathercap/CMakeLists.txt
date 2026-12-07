add_executable(WeatherCapTest
    "${CMAKE_CURRENT_SOURCE_DIR}/weathercap_test.cpp"
)

target_compile_features(WeatherCapTest PRIVATE cxx_std_20)

target_include_directories(WeatherCapTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(WeatherCapTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME weathercap COMMAND WeatherCapTest)
