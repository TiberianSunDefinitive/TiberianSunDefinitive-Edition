add_executable(WeatherWord
    "${CMAKE_CURRENT_SOURCE_DIR}/weatherwordtest.cpp"
)

target_compile_features(WeatherWord PRIVATE cxx_std_20)

target_include_directories(WeatherWord PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(WeatherWord PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME weatherword COMMAND WeatherWord)
