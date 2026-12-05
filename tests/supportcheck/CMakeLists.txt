add_executable(SupportCheck
    "${CMAKE_CURRENT_SOURCE_DIR}/supportchecktest.cpp"
)

target_compile_features(SupportCheck PRIVATE cxx_std_20)

target_include_directories(SupportCheck PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SupportCheck PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME supportcheck COMMAND SupportCheck)
