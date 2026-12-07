add_executable(LowPowerAnimTest
    "${CMAKE_CURRENT_SOURCE_DIR}/lowpoweranimtest.cpp"
)

target_compile_features(LowPowerAnimTest PRIVATE cxx_std_20)

target_include_directories(LowPowerAnimTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(LowPowerAnimTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(LowPowerAnimTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME lowpoweranim COMMAND LowPowerAnimTest)
