add_executable(HudAudio
    "${CMAKE_CURRENT_SOURCE_DIR}/hudaudiotest.cpp"
)

target_compile_features(HudAudio PRIVATE cxx_std_20)

target_include_directories(HudAudio PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(HudAudio PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME hudaudio COMMAND HudAudio)
