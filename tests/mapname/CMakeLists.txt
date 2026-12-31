add_executable(MapNameTests
    "${CMAKE_CURRENT_SOURCE_DIR}/mapnametest.cpp"
    "${CMAKE_SOURCE_DIR}/code/mapname.cpp"
    "${CMAKE_SOURCE_DIR}/code/maptext.cpp"
)
target_compile_features(MapNameTests PRIVATE cxx_std_20)
target_include_directories(MapNameTests PRIVATE "${CMAKE_SOURCE_DIR}/code")
target_compile_definitions(MapNameTests PRIVATE NOMINMAX)
target_compile_options(MapNameTests PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)
set_target_properties(MapNameTests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
add_test(NAME mapname COMMAND MapNameTests)
