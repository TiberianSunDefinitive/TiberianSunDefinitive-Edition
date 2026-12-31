add_executable(JumpjetPackTest
    "${CMAKE_CURRENT_SOURCE_DIR}/jumpjetpacktest.cpp"
)

target_compile_features(JumpjetPackTest PRIVATE cxx_std_20)

target_include_directories(JumpjetPackTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(JumpjetPackTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME jumpjetpack COMMAND JumpjetPackTest)
