# The premultiplied blend arithmetic (shellblend.h) is header-only and has no engine dependencies, so the
# harness compiles alone. The entry point stays here so the recursive glob building OpenTS
# cannot pick it up.
add_executable(ShellBlendTest
    "${CMAKE_CURRENT_SOURCE_DIR}/shellblendtest.cpp"
)

target_compile_features(ShellBlendTest PRIVATE cxx_std_20)

target_include_directories(ShellBlendTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(ShellBlendTest PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(ShellBlendTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(ShellBlendTest PRIVATE kernel32 user32 shell32)

set_target_properties(ShellBlendTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME shellblend COMMAND ShellBlendTest)
