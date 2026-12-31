# The speech envelope, its worker hand-over, the SOS decoder and miniaudio (with stb_vorbis) are
# compiled straight into the harness. They live in code/, which the OpenTS target globs; this
# target lists them by name.
add_executable(AnnounceDuck
    "${CMAKE_CURRENT_SOURCE_DIR}/announceducktest.cpp"
    "${CMAKE_SOURCE_DIR}/code/speechenvelope.cpp"
    "${CMAKE_SOURCE_DIR}/code/speechenvelopejob.cpp"
    "${CMAKE_SOURCE_DIR}/code/soscodec.cpp"
    "${CMAKE_SOURCE_DIR}/code/miniaudio_impl.c"
)

target_compile_features(AnnounceDuck PRIVATE cxx_std_20)

target_include_directories(AnnounceDuck PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
    "${CMAKE_SOURCE_DIR}/thirdparty/miniaudio"
    "${CMAKE_SOURCE_DIR}/thirdparty/stb"
)

target_compile_definitions(AnnounceDuck PRIVATE
    WIN32 _WINDOWS _MBCS NOMINMAX
    MA_NO_DEVICE_IO MA_NO_ENGINE MA_NO_NODE_GRAPH MA_NO_RESOURCE_MANAGER
    MA_NO_ENCODING MA_NO_GENERATION MA_NO_MP3
)

target_compile_options(AnnounceDuck PRIVATE
    $<$<CONFIG:Debug>:$<$<COMPILE_LANGUAGE:CXX>:/MTd /EHsc /Zc:__cplusplus ${OPENTS_ARCH_SSE2} /fp:precise>>
    $<$<CONFIG:Debug>:$<$<COMPILE_LANGUAGE:C>:/MTd ${OPENTS_ARCH_SSE2} /fp:precise>>
    $<$<CONFIG:Release>:$<$<COMPILE_LANGUAGE:CXX>:/MT /EHsc /Zc:__cplusplus ${OPENTS_ARCH_SSE2} /fp:precise>>
    $<$<CONFIG:Release>:$<$<COMPILE_LANGUAGE:C>:/MT ${OPENTS_ARCH_SSE2} /fp:precise>>
)

target_link_libraries(AnnounceDuck PRIVATE kernel32 user32 shell32)

set_target_properties(AnnounceDuck PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME announceduck COMMAND AnnounceDuck)
