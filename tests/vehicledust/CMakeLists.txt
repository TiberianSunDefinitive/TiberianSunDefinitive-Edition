add_executable(VehicleDustTest
    "${CMAKE_CURRENT_SOURCE_DIR}/vehicledusttest.cpp"
)

target_compile_features(VehicleDustTest PRIVATE cxx_std_20)

target_include_directories(VehicleDustTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(VehicleDustTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME vehicledust COMMAND VehicleDustTest)
