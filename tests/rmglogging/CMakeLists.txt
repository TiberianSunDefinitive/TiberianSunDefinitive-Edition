add_executable(RMGLoggingTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgloggingtest.cpp"
)

target_compile_features(RMGLoggingTest PRIVATE cxx_std_20)

target_include_directories(RMGLoggingTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RMGLoggingTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmglogging COMMAND RMGLoggingTest)
