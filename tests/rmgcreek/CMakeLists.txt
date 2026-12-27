add_executable(RMGCreekTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgcreektest.cpp"
)

target_compile_features(RMGCreekTest PRIVATE cxx_std_20)

target_include_directories(RMGCreekTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RMGCreekTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgcreek COMMAND RMGCreekTest)
