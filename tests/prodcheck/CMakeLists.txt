add_executable(ProdCheckTest
    "${CMAKE_CURRENT_SOURCE_DIR}/prodchecktest.cpp"
)

target_compile_features(ProdCheckTest PRIVATE cxx_std_20)

target_include_directories(ProdCheckTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(ProdCheckTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(ProdCheckTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME prodcheck COMMAND ProdCheckTest)
