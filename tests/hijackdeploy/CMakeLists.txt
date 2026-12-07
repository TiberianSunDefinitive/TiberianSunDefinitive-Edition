add_executable(HijackDeployTest
    "${CMAKE_CURRENT_SOURCE_DIR}/hijackdeploytest.cpp"
)

target_compile_features(HijackDeployTest PRIVATE cxx_std_20)

target_include_directories(HijackDeployTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(HijackDeployTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME hijackdeploy COMMAND HijackDeployTest)
