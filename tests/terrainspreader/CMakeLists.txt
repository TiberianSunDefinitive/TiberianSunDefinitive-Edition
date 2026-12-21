add_executable(TerrainSpreaderTest
    "${CMAKE_CURRENT_SOURCE_DIR}/terrainspreadertest.cpp"
)

target_compile_features(TerrainSpreaderTest PRIVATE cxx_std_20)

target_include_directories(TerrainSpreaderTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TerrainSpreaderTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME terrainspreader COMMAND TerrainSpreaderTest)
