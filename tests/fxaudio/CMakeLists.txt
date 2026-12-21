add_executable(FxAudioTest
    "${CMAKE_CURRENT_SOURCE_DIR}/fxaudiotest.cpp"
)

target_compile_features(FxAudioTest PRIVATE cxx_std_20)

target_include_directories(FxAudioTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(FxAudioTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME fxaudio COMMAND FxAudioTest)
