# The stall reaction is header-only.
add_executable(AdaptDelayContract
    "${CMAKE_CURRENT_SOURCE_DIR}/adaptdelaycontract.cpp"
    "${CMAKE_SOURCE_DIR}/code/netsemantic.cpp"
)

target_compile_features(AdaptDelayContract PRIVATE cxx_std_20)

target_include_directories(AdaptDelayContract PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_options(AdaptDelayContract PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(AdaptDelayContract PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME adaptdelay COMMAND AdaptDelayContract)
