add_executable(TunnelRoofTest
    "${CMAKE_CURRENT_SOURCE_DIR}/tunnelroof_test.cpp"
)

target_compile_features(TunnelRoofTest PRIVATE cxx_std_20)

target_include_directories(TunnelRoofTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TunnelRoofTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME tunnelroof COMMAND TunnelRoofTest)
