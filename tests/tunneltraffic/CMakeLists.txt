add_executable(TunnelTrafficTest
    "${CMAKE_CURRENT_SOURCE_DIR}/tunneltraffictest.cpp"
)

target_compile_features(TunnelTrafficTest PRIVATE cxx_std_20)

target_include_directories(TunnelTrafficTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TunnelTrafficTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME tunneltraffic COMMAND TunnelTrafficTest)
