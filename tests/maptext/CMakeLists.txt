add_executable(MapTextTests
    "${CMAKE_CURRENT_SOURCE_DIR}/maptexttest.cpp"
    "${CMAKE_SOURCE_DIR}/code/maptext.cpp"
)
target_compile_features(MapTextTests PRIVATE cxx_std_20)
target_include_directories(MapTextTests PRIVATE "${CMAKE_SOURCE_DIR}/code")
target_compile_definitions(MapTextTests PRIVATE NOMINMAX)
target_compile_options(MapTextTests PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)
set_target_properties(MapTextTests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
add_test(NAME maptext COMMAND MapTextTests)
