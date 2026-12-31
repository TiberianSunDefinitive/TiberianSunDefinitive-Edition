add_executable(Tc32LooksTest
    "${CMAKE_CURRENT_SOURCE_DIR}/tc32lookstest.cpp"
    "${CMAKE_SOURCE_DIR}/code/tc32/tc32.cpp"
    "${CMAKE_SOURCE_DIR}/code/tc32/tc_registry.cpp"
    "${CMAKE_SOURCE_DIR}/code/zstdfile.cpp"
)

target_compile_features(Tc32LooksTest PRIVATE cxx_std_20)

target_include_directories(Tc32LooksTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_link_libraries(Tc32LooksTest PRIVATE zstd)

set_target_properties(Tc32LooksTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME tc32looks COMMAND Tc32LooksTest)
