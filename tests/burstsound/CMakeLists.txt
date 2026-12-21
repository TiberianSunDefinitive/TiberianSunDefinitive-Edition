add_executable(BurstSoundTest
    "${CMAKE_CURRENT_SOURCE_DIR}/burstsoundtest.cpp"
)

target_compile_features(BurstSoundTest PRIVATE cxx_std_20)

target_include_directories(BurstSoundTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(BurstSoundTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(BurstSoundTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME burstsound COMMAND BurstSoundTest)
