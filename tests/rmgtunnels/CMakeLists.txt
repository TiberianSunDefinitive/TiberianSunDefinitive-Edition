add_executable(RMGTunnelsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgtunnelstest.cpp"
)

target_compile_features(RMGTunnelsTest PRIVATE cxx_std_20)

target_include_directories(RMGTunnelsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RMGTunnelsTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgtunnels COMMAND RMGTunnelsTest)
