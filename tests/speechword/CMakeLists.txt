add_executable(SpeechWordTest
    "${CMAKE_CURRENT_SOURCE_DIR}/speechwordtest.cpp"
)

target_compile_features(SpeechWordTest PRIVATE cxx_std_20)

target_include_directories(SpeechWordTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SpeechWordTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME speechword COMMAND SpeechWordTest)
