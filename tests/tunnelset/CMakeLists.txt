add_executable(TunnelSetTest
    "${CMAKE_CURRENT_SOURCE_DIR}/tunnelsettest.cpp"
)

target_compile_features(TunnelSetTest PRIVATE cxx_std_20)

target_include_directories(TunnelSetTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TunnelSetTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME tunnelset COMMAND TunnelSetTest)
