add_executable(SpeechQueueTest
    "${CMAKE_CURRENT_SOURCE_DIR}/speechqueuetest.cpp"
)

target_compile_features(SpeechQueueTest PRIVATE cxx_std_20)

target_include_directories(SpeechQueueTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SpeechQueueTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME speechqueue COMMAND SpeechQueueTest)
