add_executable(AudioSampleTest
    "${CMAKE_CURRENT_SOURCE_DIR}/audiosampletest.cpp"
)

target_compile_features(AudioSampleTest PRIVATE cxx_std_20)

target_include_directories(AudioSampleTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AudioSampleTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME audiosample COMMAND AudioSampleTest)
