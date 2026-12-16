add_executable(RmgHalfCliff
    "${CMAKE_CURRENT_SOURCE_DIR}/rmghalfclifftest.cpp"
)

target_compile_features(RmgHalfCliff PRIVATE cxx_std_20)

target_include_directories(RmgHalfCliff PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RmgHalfCliff PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmghalfcliff COMMAND RmgHalfCliff)
