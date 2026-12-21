add_executable(BeaconDeleteTest
    "${CMAKE_CURRENT_SOURCE_DIR}/beacondelete_test.cpp"
)

target_compile_features(BeaconDeleteTest PRIVATE cxx_std_20)

target_include_directories(BeaconDeleteTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(BeaconDeleteTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME beacondelete COMMAND BeaconDeleteTest)
