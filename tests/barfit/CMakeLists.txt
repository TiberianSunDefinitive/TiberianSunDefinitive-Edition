# Command bar group tab geometry and fit sums test
add_executable(BarFit
    "${CMAKE_CURRENT_SOURCE_DIR}/barfittest.cpp"
)

target_compile_features(BarFit PRIVATE cxx_std_20)

target_include_directories(BarFit PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_options(BarFit PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(BarFit PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME barfit COMMAND BarFit)
