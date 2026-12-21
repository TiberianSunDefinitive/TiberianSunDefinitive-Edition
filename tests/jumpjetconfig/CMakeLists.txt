add_executable(JumpjetConfigTest
    "${CMAKE_CURRENT_SOURCE_DIR}/jumpjetconfigtest.cpp"
)

target_compile_features(JumpjetConfigTest PRIVATE cxx_std_20)

target_include_directories(JumpjetConfigTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(JumpjetConfigTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME jumpjetconfig COMMAND JumpjetConfigTest)
