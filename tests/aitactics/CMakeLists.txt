add_executable(AITacticsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/aitacticstest.cpp"
)

target_compile_features(AITacticsTest PRIVATE cxx_std_20)

target_include_directories(AITacticsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AITacticsTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME aitactics COMMAND AITacticsTest)
