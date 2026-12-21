add_executable(WalkRateTest
    "${CMAKE_CURRENT_SOURCE_DIR}/walkratetest.cpp"
)

target_compile_features(WalkRateTest PRIVATE cxx_std_20)

target_include_directories(WalkRateTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(WalkRateTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME walkrate COMMAND WalkRateTest)
