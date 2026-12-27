add_executable(GroundGlowTest
    "${CMAKE_CURRENT_SOURCE_DIR}/groundglow_test.cpp"
)

target_compile_features(GroundGlowTest PRIVATE cxx_std_20)

target_include_directories(GroundGlowTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(GroundGlowTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME groundglow COMMAND GroundGlowTest)
