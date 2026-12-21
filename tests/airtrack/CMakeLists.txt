add_executable(AirTrackTest
    "${CMAKE_CURRENT_SOURCE_DIR}/airtrack_test.cpp"
)

target_compile_features(AirTrackTest PRIVATE cxx_std_20)

target_include_directories(AirTrackTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AirTrackTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME airtrack COMMAND AirTrackTest)
