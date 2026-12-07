add_executable(NetFocusContract
    "${CMAKE_CURRENT_SOURCE_DIR}/netfocuscontract.cpp"
)

target_compile_features(NetFocusContract PRIVATE cxx_std_20)

target_include_directories(NetFocusContract PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(NetFocusContract PRIVATE
    WIN32 _WINDOWS _MBCS NOMINMAX
    SOURCE_ROOT="${CMAKE_SOURCE_DIR}"
)

target_compile_options(NetFocusContract PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(NetFocusContract PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME netfocus COMMAND NetFocusContract)
