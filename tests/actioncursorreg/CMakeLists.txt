add_executable(ActionCursorRegTest
    "${CMAKE_CURRENT_SOURCE_DIR}/actioncursorregtest.cpp"
)

target_compile_features(ActionCursorRegTest PRIVATE cxx_std_20)

target_include_directories(ActionCursorRegTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(ActionCursorRegTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(ActionCursorRegTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME actioncursorreg COMMAND ActionCursorRegTest)
