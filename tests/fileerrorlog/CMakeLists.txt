add_executable(FileErrorLogTest
    "${CMAKE_CURRENT_SOURCE_DIR}/fileerrorlogtest.cpp"
    "${CMAKE_SOURCE_DIR}/code/fileerrorlog.cpp"
    "${CMAKE_SOURCE_DIR}/code/rawfile.cpp"
)

target_compile_features(FileErrorLogTest PRIVATE cxx_std_20)

target_include_directories(FileErrorLogTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(FileErrorLogTest PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(FileErrorLogTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(FileErrorLogTest PRIVATE kernel32)

set_target_properties(FileErrorLogTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME fileerrorlog COMMAND FileErrorLogTest)
