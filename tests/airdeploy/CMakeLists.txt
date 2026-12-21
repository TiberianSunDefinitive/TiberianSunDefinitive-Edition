add_executable(AirDeployTest
    "${CMAKE_CURRENT_SOURCE_DIR}/airdeploytest.cpp"
)

target_compile_features(AirDeployTest PRIVATE cxx_std_20)

target_include_directories(AirDeployTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AirDeployTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME airdeploy COMMAND AirDeployTest)
