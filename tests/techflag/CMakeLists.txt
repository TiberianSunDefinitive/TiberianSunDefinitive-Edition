add_executable(TechFlagTest
    "${CMAKE_CURRENT_SOURCE_DIR}/techflagtest.cpp"
    "${CMAKE_SOURCE_DIR}/code/tc32/tc32.cpp"
    "${CMAKE_SOURCE_DIR}/code/tc32/tc_registry.cpp"
    "${CMAKE_SOURCE_DIR}/code/zstdfile.cpp"
)

target_compile_features(TechFlagTest PRIVATE cxx_std_20)

target_include_directories(TechFlagTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_link_libraries(TechFlagTest PRIVATE zstd)

set_target_properties(TechFlagTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME techflag COMMAND TechFlagTest)
