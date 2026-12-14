add_executable(AILearnTest
    "${CMAKE_CURRENT_SOURCE_DIR}/ailearntest.cpp"
)

target_compile_features(AILearnTest PRIVATE cxx_std_20)

target_include_directories(AILearnTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AILearnTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME ailearn COMMAND AILearnTest)
