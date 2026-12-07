add_executable(ScreenShakeContract
    "${CMAKE_CURRENT_SOURCE_DIR}/screenshakecontract.cpp"
)

target_compile_features(ScreenShakeContract PRIVATE cxx_std_20)

target_include_directories(ScreenShakeContract PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(ScreenShakeContract PRIVATE
    WIN32 _WINDOWS _MBCS NOMINMAX
    SOURCE_ROOT="${CMAKE_SOURCE_DIR}"
)

target_compile_options(ScreenShakeContract PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(ScreenShakeContract PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME screenshake COMMAND ScreenShakeContract)
