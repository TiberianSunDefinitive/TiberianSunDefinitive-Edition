add_executable(BarracksFlagTest
    "${CMAKE_CURRENT_SOURCE_DIR}/barracksflagtest.cpp"
    "${CMAKE_SOURCE_DIR}/code/tc32/tc32.cpp"
    "${CMAKE_SOURCE_DIR}/code/tc32/tc_registry.cpp"
    "${CMAKE_SOURCE_DIR}/code/zstdfile.cpp"
)

target_compile_features(BarracksFlagTest PRIVATE cxx_std_20)

target_include_directories(BarracksFlagTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_link_libraries(BarracksFlagTest PRIVATE zstd)

set_target_properties(BarracksFlagTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME barracksflag COMMAND BarracksFlagTest)
