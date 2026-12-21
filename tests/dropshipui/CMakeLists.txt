add_executable(DropshipUITest
    "${CMAKE_CURRENT_SOURCE_DIR}/dropshipuitest.cpp"
)

target_compile_features(DropshipUITest PRIVATE cxx_std_20)

target_include_directories(DropshipUITest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(DropshipUITest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(DropshipUITest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME dropshipui COMMAND DropshipUITest)
