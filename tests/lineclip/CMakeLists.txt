add_executable(LineClipTest
    "${CMAKE_CURRENT_SOURCE_DIR}/lineclip_test.cpp"
)

target_compile_features(LineClipTest PRIVATE cxx_std_20)

target_include_directories(LineClipTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(LineClipTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME lineclip COMMAND LineClipTest)
