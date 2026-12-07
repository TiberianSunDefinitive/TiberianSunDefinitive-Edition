add_executable(ScreenCapContract
    "${CMAKE_CURRENT_SOURCE_DIR}/screencapcontract.cpp"
    "${CMAKE_SOURCE_DIR}/code/imagefile.cpp"
)

target_compile_features(ScreenCapContract PRIVATE cxx_std_20)

target_include_directories(ScreenCapContract PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(ScreenCapContract PRIVATE
    WIN32 _WINDOWS _MBCS NOMINMAX
    SOURCE_ROOT="${CMAKE_SOURCE_DIR}"
)

target_compile_options(ScreenCapContract PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(ScreenCapContract PRIVATE kernel32 ole32 windowscodecs)

set_target_properties(ScreenCapContract PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME screencap COMMAND ScreenCapContract)
