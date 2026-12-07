add_executable(EngineerMultiTest
    "${CMAKE_CURRENT_SOURCE_DIR}/engineermultitest.cpp"
)

target_compile_features(EngineerMultiTest PRIVATE cxx_std_20)

target_include_directories(EngineerMultiTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(EngineerMultiTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME engineermulti COMMAND EngineerMultiTest)
