add_executable(HarvKindTest
    "${CMAKE_CURRENT_SOURCE_DIR}/harvkindtest.cpp"
)

target_compile_features(HarvKindTest PRIVATE cxx_std_20)

target_include_directories(HarvKindTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(HarvKindTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME harvkind COMMAND HarvKindTest)
