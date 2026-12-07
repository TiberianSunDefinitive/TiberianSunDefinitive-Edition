add_executable(AnimStopSoundTest
    "${CMAKE_CURRENT_SOURCE_DIR}/animstopsoundtest.cpp"
)

target_compile_features(AnimStopSoundTest PRIVATE cxx_std_20)

target_include_directories(AnimStopSoundTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AnimStopSoundTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME animstopsound COMMAND AnimStopSoundTest)
