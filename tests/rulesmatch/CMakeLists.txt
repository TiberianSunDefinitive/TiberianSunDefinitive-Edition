# The match hash folding is header-only and has no engine dependencies.
add_executable(RulesMatchContract
    "${CMAKE_CURRENT_SOURCE_DIR}/rulesmatchcontract.cpp"
)

target_compile_features(RulesMatchContract PRIVATE cxx_std_20)

target_include_directories(RulesMatchContract PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_options(RulesMatchContract PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(RulesMatchContract PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rulesmatch COMMAND RulesMatchContract)
