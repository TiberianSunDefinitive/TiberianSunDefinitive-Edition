add_executable(GroupSelect
    "${CMAKE_CURRENT_SOURCE_DIR}/groupselecttest.cpp"
)

target_compile_features(GroupSelect PRIVATE cxx_std_20)

target_include_directories(GroupSelect PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(GroupSelect PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME groupselect COMMAND GroupSelect)
