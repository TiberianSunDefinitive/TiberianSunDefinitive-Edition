add_executable(ClipEncodeContract
    "${CMAKE_CURRENT_SOURCE_DIR}/clipencodecontract.cpp"
    "${CMAKE_SOURCE_DIR}/code/clipencoder.cpp"
    "${CMAKE_SOURCE_DIR}/code/clipring.cpp"
)

target_compile_features(ClipEncodeContract PRIVATE cxx_std_20)

target_include_directories(ClipEncodeContract PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(ClipEncodeContract PRIVATE
    WIN32 _WINDOWS _MBCS NOMINMAX
    SOURCE_ROOT="${CMAKE_SOURCE_DIR}"
)

target_compile_options(ClipEncodeContract PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(ClipEncodeContract PRIVATE kernel32 ole32 mf mfplat mfreadwrite mfuuid)

set_target_properties(ClipEncodeContract PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME clipencode COMMAND ClipEncodeContract)
