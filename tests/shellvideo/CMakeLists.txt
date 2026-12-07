add_executable(ShellVideoTest
    "${CMAKE_CURRENT_SOURCE_DIR}/shellvideotest.cpp"
    "${CMAKE_SOURCE_DIR}/code/shellvideo.cpp"
)

target_compile_features(ShellVideoTest PRIVATE cxx_std_20)

target_include_directories(ShellVideoTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(ShellVideoTest PRIVATE WIN32 _WINDOWS _MBCS)

target_compile_options(ShellVideoTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(ShellVideoTest PRIVATE kernel32 user32 shell32 mfplat mfreadwrite mfuuid ole32 propsys)

set_target_properties(ShellVideoTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME shellvideo COMMAND ShellVideoTest)
