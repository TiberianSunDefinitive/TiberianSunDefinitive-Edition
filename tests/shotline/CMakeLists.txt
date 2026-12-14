add_executable(ShotLineTest
    "${CMAKE_CURRENT_SOURCE_DIR}/shotlinetest.cpp"
)

target_compile_features(ShotLineTest PRIVATE cxx_std_20)

target_include_directories(ShotLineTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ShotLineTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME shotline COMMAND ShotLineTest)
