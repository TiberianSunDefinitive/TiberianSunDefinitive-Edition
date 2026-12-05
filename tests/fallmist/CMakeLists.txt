add_executable(FallMistTest
    "${CMAKE_CURRENT_SOURCE_DIR}/fallmisttest.cpp"
)

target_compile_features(FallMistTest PRIVATE cxx_std_20)

target_include_directories(FallMistTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(FallMistTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME fallmist COMMAND FallMistTest)
