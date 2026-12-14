# The keyboard hold rule and the hook thread start are compiled straight into the harness. They live
# in code/ but have no engine dependencies, so the harness compiles them alone. The entry point stays here so
# the recursive glob building OpenTS cannot pick it up.
add_executable(KeyHold
    "${CMAKE_CURRENT_SOURCE_DIR}/keyholdcontract.cpp"
    "${CMAKE_SOURCE_DIR}/code/keyholdrule.cpp"
    "${CMAKE_SOURCE_DIR}/code/keyholdthread.cpp"
)

target_compile_features(KeyHold PRIVATE cxx_std_20)

target_include_directories(KeyHold PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(KeyHold PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(KeyHold PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(KeyHold PRIVATE kernel32 user32 shell32)

set_target_properties(KeyHold PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME keyhold COMMAND KeyHold)
