add_executable(DeployedVehicleTest
    "${CMAKE_CURRENT_SOURCE_DIR}/deployedvehicletest.cpp"
)

target_compile_features(DeployedVehicleTest PRIVATE cxx_std_20)

target_include_directories(DeployedVehicleTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(DeployedVehicleTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME deployedvehicle COMMAND DeployedVehicleTest)
