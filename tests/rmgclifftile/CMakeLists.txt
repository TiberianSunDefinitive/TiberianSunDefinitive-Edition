add_executable(RmgCliffTile
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgclifftile_test.cpp"
)

target_compile_features(RmgCliffTile PRIVATE cxx_std_20)

target_include_directories(RmgCliffTile PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RmgCliffTile PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgclifftile COMMAND RmgCliffTile)
