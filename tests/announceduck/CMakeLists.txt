# The speech envelope, its worker hand-over and the SOS decoder are compiled straight into the harness. They live in
# code/, which the OpenTS target globs; this target lists them by name.
add_executable(AnnounceDuck
    "${CMAKE_CURRENT_SOURCE_DIR}/announceducktest.cpp"
    "${CMAKE_SOURCE_DIR}/code/speechenvelope.cpp"
    "${CMAKE_SOURCE_DIR}/code/speechenvelopejob.cpp"
    "${CMAKE_SOURCE_DIR}/code/soscodec.cpp"
)

target_compile_features(AnnounceDuck PRIVATE cxx_std_20)

target_include_directories(AnnounceDuck PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(AnnounceDuck PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(AnnounceDuck PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus ${OPENTS_ARCH_SSE2} /fp:precise>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus ${OPENTS_ARCH_SSE2} /fp:precise>
)

target_link_libraries(AnnounceDuck PRIVATE kernel32 user32 shell32)

set_target_properties(AnnounceDuck PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME announceduck COMMAND AnnounceDuck)
