add_executable(AudioDspTest
    "${CMAKE_CURRENT_SOURCE_DIR}/audiodsptest.cpp"
)

target_compile_features(AudioDspTest PRIVATE cxx_std_20)

target_include_directories(AudioDspTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AudioDspTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME audiodsp COMMAND AudioDspTest)
