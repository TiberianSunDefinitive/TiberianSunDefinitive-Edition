# Super weapon unaffordable-state logic test
add_executable(SuperCost
    "${CMAKE_CURRENT_SOURCE_DIR}/supercosttest.cpp"
    "${CMAKE_SOURCE_DIR}/code/supercost.cpp"
)

target_compile_features(SuperCost PRIVATE cxx_std_20)

target_include_directories(SuperCost PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_options(SuperCost PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(SuperCost PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME supercost COMMAND SuperCost)
