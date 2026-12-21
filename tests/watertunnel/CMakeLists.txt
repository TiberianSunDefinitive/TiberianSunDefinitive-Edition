add_executable(WaterTunnelTest
    "${CMAKE_CURRENT_SOURCE_DIR}/watertunneltest.cpp"
)

target_compile_features(WaterTunnelTest PRIVATE cxx_std_20)

target_include_directories(WaterTunnelTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(WaterTunnelTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME watertunnel COMMAND WaterTunnelTest)
