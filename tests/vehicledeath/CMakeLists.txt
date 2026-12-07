add_executable(VehicleDeathTest
    "${CMAKE_CURRENT_SOURCE_DIR}/vehicledeath_test.cpp"
)

target_compile_features(VehicleDeathTest PRIVATE cxx_std_20)

target_include_directories(VehicleDeathTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(VehicleDeathTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME vehicledeath COMMAND VehicleDeathTest)
