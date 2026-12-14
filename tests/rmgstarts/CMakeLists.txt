
add_executable(RmgStarts
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgstartstest.cpp"
)

target_compile_features(RmgStarts PRIVATE cxx_std_20)

target_include_directories(RmgStarts PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RmgStarts PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgstarts COMMAND RmgStarts)
