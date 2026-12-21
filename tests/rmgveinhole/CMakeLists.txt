add_executable(RMGVeinholeTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgveinholetest.cpp"
)

target_compile_features(RMGVeinholeTest PRIVATE cxx_std_20)

target_include_directories(RMGVeinholeTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RMGVeinholeTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgveinhole COMMAND RMGVeinholeTest)
