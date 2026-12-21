add_executable(CrateTallyTest
    "${CMAKE_CURRENT_SOURCE_DIR}/cratetallytest.cpp"
)

target_compile_features(CrateTallyTest PRIVATE cxx_std_20)

target_include_directories(CrateTallyTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(CrateTallyTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME cratetally COMMAND CrateTallyTest)
