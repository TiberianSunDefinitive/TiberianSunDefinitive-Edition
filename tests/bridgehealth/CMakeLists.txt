add_executable(BridgeHealthTest
    "${CMAKE_CURRENT_SOURCE_DIR}/bridgehealthtest.cpp"
)

target_compile_features(BridgeHealthTest PRIVATE cxx_std_20)

target_include_directories(BridgeHealthTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(BridgeHealthTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME bridgehealth COMMAND BridgeHealthTest)
