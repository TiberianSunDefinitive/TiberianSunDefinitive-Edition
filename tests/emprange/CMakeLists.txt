add_executable(EmpRangeTest
    "${CMAKE_CURRENT_SOURCE_DIR}/emprangetest.cpp"
)

target_compile_features(EmpRangeTest PRIVATE cxx_std_20)

target_include_directories(EmpRangeTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(EmpRangeTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(EmpRangeTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME emprange COMMAND EmpRangeTest)
