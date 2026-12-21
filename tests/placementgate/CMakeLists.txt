add_executable(PlacementGateTest
    "${CMAKE_CURRENT_SOURCE_DIR}/placementgate_test.cpp"
)

target_compile_features(PlacementGateTest PRIVATE cxx_std_20)

target_include_directories(PlacementGateTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(PlacementGateTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME placementgate COMMAND PlacementGateTest)
