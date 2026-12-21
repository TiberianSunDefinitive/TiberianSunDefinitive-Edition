add_executable(MusicDirectorTest
    "${CMAKE_CURRENT_SOURCE_DIR}/musicdirectortest.cpp"
)

target_compile_features(MusicDirectorTest PRIVATE cxx_std_20)

target_include_directories(MusicDirectorTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(MusicDirectorTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME musicdirector COMMAND MusicDirectorTest)
