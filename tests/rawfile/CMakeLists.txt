# RawFileClass is compiled straight into the harness along with dbgprint.
# It lives outside code/ so that the recursive glob building the engine
# cannot pick this target's entry point up.
add_executable(RawFileTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rawfiletest.cpp"
    "${CMAKE_SOURCE_DIR}/code/rawfile.cpp"
    "${CMAKE_SOURCE_DIR}/code/fileerrorlog.cpp"
    "${CMAKE_SOURCE_DIR}/code/dbgprint.cpp"
)

target_compile_features(RawFileTest PRIVATE cxx_std_20)

target_include_directories(RawFileTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
    "${OPENTS_GENERATED_DIR}"
)

add_dependencies(RawFileTest OpenTSBuildStamp)

target_compile_definitions(RawFileTest PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(RawFileTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(RawFileTest PRIVATE kernel32 user32)

set_target_properties(RawFileTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rawfile COMMAND RawFileTest)
