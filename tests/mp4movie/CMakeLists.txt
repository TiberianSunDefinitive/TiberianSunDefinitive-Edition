add_executable(Mp4MovieTest
    "${CMAKE_CURRENT_SOURCE_DIR}/mp4movietest.cpp"
    "${CMAKE_SOURCE_DIR}/code/mp4movie.cpp"
    "${CMAKE_SOURCE_DIR}/code/shellvideo.cpp"
)

target_compile_features(Mp4MovieTest PRIVATE cxx_std_20)

target_include_directories(Mp4MovieTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(Mp4MovieTest PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(Mp4MovieTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(Mp4MovieTest PRIVATE kernel32 user32 shell32 mfplat mfreadwrite mfuuid ole32 propsys dsound)

set_target_properties(Mp4MovieTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME mp4movie COMMAND Mp4MovieTest)
