add_executable(HdTerrainTest
    "${CMAKE_CURRENT_SOURCE_DIR}/hdterrain_test.cpp"
    "${CMAKE_SOURCE_DIR}/code/tc32/tc32.cpp"
    "${CMAKE_SOURCE_DIR}/code/tc32/tc_registry.cpp"
    "${CMAKE_SOURCE_DIR}/code/zstdfile.cpp"
)

target_compile_features(HdTerrainTest PRIVATE cxx_std_20)

target_include_directories(HdTerrainTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_link_libraries(HdTerrainTest PRIVATE zstd)

set_target_properties(HdTerrainTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME hdterrain COMMAND HdTerrainTest)
