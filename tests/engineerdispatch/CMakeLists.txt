# Smart multi-engineer dispatch across clustered capture and repair targets test
add_executable(EngineerDispatch
    "${CMAKE_CURRENT_SOURCE_DIR}/engineerdispatchtest.cpp"
)

target_compile_features(EngineerDispatch PRIVATE cxx_std_20)

target_include_directories(EngineerDispatch PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_options(EngineerDispatch PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(EngineerDispatch PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME engineerdispatch COMMAND EngineerDispatch)
