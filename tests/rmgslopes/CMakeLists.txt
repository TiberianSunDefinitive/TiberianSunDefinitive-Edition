add_executable(RMGSlopesTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgslopestest.cpp"
)

target_compile_features(RMGSlopesTest PRIVATE cxx_std_20)

target_include_directories(RMGSlopesTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RMGSlopesTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgslopes COMMAND RMGSlopesTest)
