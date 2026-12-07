add_executable(InputLockContract
    "${CMAKE_CURRENT_SOURCE_DIR}/inputlockcontract.cpp"
)

target_compile_features(InputLockContract PRIVATE cxx_std_20)

target_include_directories(InputLockContract PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(InputLockContract PRIVATE
    WIN32 _WINDOWS _MBCS NOMINMAX
    SOURCE_ROOT="${CMAKE_SOURCE_DIR}"
)

target_compile_options(InputLockContract PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(InputLockContract PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME inputlock COMMAND InputLockContract)
