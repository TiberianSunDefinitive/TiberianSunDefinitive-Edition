add_executable(ActionNameResolveTest
    "${CMAKE_CURRENT_SOURCE_DIR}/actionnameresolve_test.cpp"
)

target_compile_features(ActionNameResolveTest PRIVATE cxx_std_20)

target_include_directories(ActionNameResolveTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ActionNameResolveTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME actionnameresolve COMMAND ActionNameResolveTest)
