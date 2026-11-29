# Super weapon alert list filter contract test
add_executable(AlertList
    "${CMAKE_CURRENT_SOURCE_DIR}/alertlisttest.cpp"
)

target_compile_features(AlertList PRIVATE cxx_std_20)

target_include_directories(AlertList PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_options(AlertList PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(AlertList PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME alertlist COMMAND AlertList)
