add_executable(AAProximityTest
    "${CMAKE_CURRENT_SOURCE_DIR}/aaproximitytest.cpp"
)

target_compile_features(AAProximityTest PRIVATE cxx_std_20)

target_include_directories(AAProximityTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AAProximityTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME aaproximity COMMAND AAProximityTest)
