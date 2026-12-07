add_executable(NodSeedTest
    "${CMAKE_CURRENT_SOURCE_DIR}/nodseedtest.cpp"
)

target_compile_features(NodSeedTest PRIVATE cxx_std_20)

target_include_directories(NodSeedTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(NodSeedTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME nodseed COMMAND NodSeedTest)
