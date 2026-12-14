add_executable(ScanWaveTest
    "${CMAKE_CURRENT_SOURCE_DIR}/scanwave_test.cpp"
)

target_compile_features(ScanWaveTest PRIVATE cxx_std_20)

target_include_directories(ScanWaveTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(ScanWaveTest PRIVATE
    SCANWAVE_MAP_CPP="${CMAKE_SOURCE_DIR}/code/map.cpp"
)

set_target_properties(ScanWaveTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME scanwave COMMAND ScanWaveTest)
