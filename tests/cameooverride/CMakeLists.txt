add_executable(CameoOverrideContract
    "${CMAKE_CURRENT_SOURCE_DIR}/cameooverridecontract.cpp"
    "${CMAKE_SOURCE_DIR}/code/imagefile.cpp"
)

target_compile_features(CameoOverrideContract PRIVATE cxx_std_20)

target_include_directories(CameoOverrideContract PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(CameoOverrideContract PRIVATE
    WIN32 _WINDOWS _MBCS NOMINMAX
    SOURCE_ROOT="${CMAKE_SOURCE_DIR}"
)

target_compile_options(CameoOverrideContract PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(CameoOverrideContract PRIVATE kernel32 ole32 windowscodecs)

set_target_properties(CameoOverrideContract PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME cameooverride COMMAND CameoOverrideContract)
