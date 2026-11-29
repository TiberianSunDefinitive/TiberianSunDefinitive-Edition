# Volume duck bookkeeping test
add_executable(VolumeDuck
    "${CMAKE_CURRENT_SOURCE_DIR}/volumeducktest.cpp"
)

target_compile_features(VolumeDuck PRIVATE cxx_std_20)

target_include_directories(VolumeDuck PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_options(VolumeDuck PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(VolumeDuck PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME volumeduck COMMAND VolumeDuck)
