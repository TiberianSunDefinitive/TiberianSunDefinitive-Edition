add_executable(LivingRoundTest
    "${CMAKE_CURRENT_SOURCE_DIR}/livinground_test.cpp"
)

target_compile_features(LivingRoundTest PRIVATE cxx_std_20)

target_include_directories(LivingRoundTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(LivingRoundTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME livinground COMMAND LivingRoundTest)
