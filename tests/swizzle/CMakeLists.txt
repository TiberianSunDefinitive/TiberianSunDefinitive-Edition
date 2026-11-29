# The pointer swizzler a saved game is loaded through, compiled straight into the harness with
# the logger it reports to.
add_executable(SwizzleTest
    "${CMAKE_CURRENT_SOURCE_DIR}/swizzletest.cpp"
    "${CMAKE_SOURCE_DIR}/code/swizzle.cpp"
    "${CMAKE_SOURCE_DIR}/code/dbgprint.cpp"
)

target_compile_features(SwizzleTest PRIVATE cxx_std_20)

target_include_directories(SwizzleTest PRIVATE "${CMAKE_SOURCE_DIR}/code" ${OPENTS_GENERATED_DIR})
target_compile_definitions(SwizzleTest PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(SwizzleTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(SwizzleTest PRIVATE kernel32 user32)

set_target_properties(SwizzleTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME swizzle COMMAND SwizzleTest)
