add_executable(VehicleLightsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/vehiclelights_test.cpp"
)

target_compile_features(VehicleLightsTest PRIVATE cxx_std_20)

target_include_directories(VehicleLightsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(VehicleLightsTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME vehiclelights COMMAND VehicleLightsTest)
