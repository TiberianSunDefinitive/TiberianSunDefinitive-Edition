add_executable(SensorRecloakTest
    "${CMAKE_CURRENT_SOURCE_DIR}/sensorrecloaktest.cpp"
)

target_compile_features(SensorRecloakTest PRIVATE cxx_std_20)

target_include_directories(SensorRecloakTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SensorRecloakTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME sensorrecloak COMMAND SensorRecloakTest)
