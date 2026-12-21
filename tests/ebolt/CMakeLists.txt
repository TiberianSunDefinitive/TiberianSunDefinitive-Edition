add_executable(EBoltTest
    "${CMAKE_CURRENT_SOURCE_DIR}/ebolttest.cpp"
)

target_compile_features(EBoltTest PRIVATE cxx_std_20)

target_include_directories(EBoltTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(EBoltTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(EBoltTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME ebolt COMMAND EBoltTest)
