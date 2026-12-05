add_executable(TibGlowTest
    "${CMAKE_CURRENT_SOURCE_DIR}/tibglow_test.cpp"
)

target_compile_features(TibGlowTest PRIVATE cxx_std_20)

target_include_directories(TibGlowTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TibGlowTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME tibglow COMMAND TibGlowTest)
