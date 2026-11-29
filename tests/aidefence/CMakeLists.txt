# The defence rules are header-only and have no engine dependencies, so the harness compiles alone.
# The entry point stays here so the recursive glob building OpenTS cannot pick it up.
add_executable(AIDefence
    "${CMAKE_CURRENT_SOURCE_DIR}/aidefencetest.cpp"
)

target_compile_features(AIDefence PRIVATE cxx_std_20)

target_include_directories(AIDefence PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AIDefence PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME aidefence COMMAND AIDefence)
