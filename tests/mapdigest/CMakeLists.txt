add_executable(MapDigestTest
    "${CMAKE_CURRENT_SOURCE_DIR}/mapdigesttest.cpp"
)

target_compile_features(MapDigestTest PRIVATE cxx_std_20)

target_include_directories(MapDigestTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(MapDigestTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME mapdigest COMMAND MapDigestTest)
