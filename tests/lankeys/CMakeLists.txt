add_executable(LanKeysTest
    "${CMAKE_CURRENT_SOURCE_DIR}/lankeystest.cpp"
    "${CMAKE_SOURCE_DIR}/code/lankeys.cpp"
)

target_compile_features(LanKeysTest PRIVATE cxx_std_20)

target_include_directories(LanKeysTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(LanKeysTest PRIVATE
    NOMINMAX
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(LanKeysTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME lankeys COMMAND LanKeysTest)
