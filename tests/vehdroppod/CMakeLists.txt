add_executable(VehDropPodTest
    "${CMAKE_CURRENT_SOURCE_DIR}/vehdroppodtest.cpp"
)

target_compile_features(VehDropPodTest PRIVATE cxx_std_20)

target_include_directories(VehDropPodTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_options(VehDropPodTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(VehDropPodTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME vehdroppod COMMAND VehDropPodTest)
