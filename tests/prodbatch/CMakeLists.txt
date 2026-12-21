add_executable(ProdBatchTest
    "${CMAKE_CURRENT_SOURCE_DIR}/prodbatchtest.cpp"
)

target_compile_features(ProdBatchTest PRIVATE cxx_std_20)

target_include_directories(ProdBatchTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(ProdBatchTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(ProdBatchTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME prodbatch COMMAND ProdBatchTest)
