add_executable(SpeechMountsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/speechmounts_test.cpp"
)

target_compile_features(SpeechMountsTest PRIVATE cxx_std_20)

target_include_directories(SpeechMountsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SpeechMountsTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME speechmounts COMMAND SpeechMountsTest)
