add_executable(MoveRecoveryTest
    "${CMAKE_CURRENT_SOURCE_DIR}/moverecoverytest.cpp"
)

target_compile_features(MoveRecoveryTest PRIVATE cxx_std_20)

target_include_directories(MoveRecoveryTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(MoveRecoveryTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME moverecovery COMMAND MoveRecoveryTest)
