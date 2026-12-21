add_executable(BeaconPolicyTest
    "${CMAKE_CURRENT_SOURCE_DIR}/beaconpolicytest.cpp"
)

target_compile_features(BeaconPolicyTest PRIVATE cxx_std_20)

target_include_directories(BeaconPolicyTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(BeaconPolicyTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME beaconpolicy COMMAND BeaconPolicyTest)
