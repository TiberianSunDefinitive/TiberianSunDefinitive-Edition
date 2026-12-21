add_executable(ModKeysTest
    "${CMAKE_CURRENT_SOURCE_DIR}/modkeystest.cpp"
)

target_compile_features(ModKeysTest PRIVATE cxx_std_20)

target_include_directories(ModKeysTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(ModKeysTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(ModKeysTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME modkeys COMMAND ModKeysTest)
