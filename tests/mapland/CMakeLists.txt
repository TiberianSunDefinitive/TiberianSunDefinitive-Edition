add_executable(MapLandTests
    "${CMAKE_CURRENT_SOURCE_DIR}/maplandtest.cpp"
    "${CMAKE_SOURCE_DIR}/code/maptext.cpp"
    "${CMAKE_SOURCE_DIR}/code/mapland.cpp"
)
target_compile_features(MapLandTests PRIVATE cxx_std_20)
target_include_directories(MapLandTests PRIVATE "${CMAKE_SOURCE_DIR}/code")
target_compile_definitions(MapLandTests PRIVATE NOMINMAX)
target_compile_options(MapLandTests PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)
set_target_properties(MapLandTests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
add_test(NAME mapland COMMAND MapLandTests)

add_executable(MapSizeTests
    "${CMAKE_CURRENT_SOURCE_DIR}/mapsizetest.cpp"
    "${CMAKE_SOURCE_DIR}/code/maptext.cpp"
    "${CMAKE_SOURCE_DIR}/code/mapland.cpp"
)
target_compile_features(MapSizeTests PRIVATE cxx_std_20)
target_include_directories(MapSizeTests PRIVATE "${CMAKE_SOURCE_DIR}/code")
target_compile_definitions(MapSizeTests PRIVATE NOMINMAX)
target_compile_options(MapSizeTests PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)
set_target_properties(MapSizeTests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
add_test(NAME mapsize COMMAND MapSizeTests)
