add_executable(ResourcePipsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/resourcepipstest.cpp"
)

target_compile_features(ResourcePipsTest PRIVATE cxx_std_20)

target_include_directories(ResourcePipsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(ResourcePipsTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(ResourcePipsTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME resourcepips COMMAND ResourcePipsTest)
