add_executable(EngCursorTest
    "${CMAKE_CURRENT_SOURCE_DIR}/engcursortest.cpp"
)

target_compile_features(EngCursorTest PRIVATE cxx_std_20)

target_include_directories(EngCursorTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(EngCursorTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(EngCursorTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME engcursor COMMAND EngCursorTest)
