add_executable(MapObjectsTests
    "${CMAKE_CURRENT_SOURCE_DIR}/mapobjectstest.cpp"
    "${CMAKE_SOURCE_DIR}/code/mapobjects.cpp"
    "${CMAKE_SOURCE_DIR}/code/mapsettings.cpp"
    "${CMAKE_SOURCE_DIR}/code/mapland.cpp"
    "${CMAKE_SOURCE_DIR}/code/maplogic.cpp"
    "${CMAKE_SOURCE_DIR}/code/mapcatalog.cpp"
    "${CMAKE_SOURCE_DIR}/code/maprefs.cpp"
    "${CMAKE_SOURCE_DIR}/code/mapname.cpp"
    "${CMAKE_SOURCE_DIR}/code/maptext.cpp"
)
target_compile_features(MapObjectsTests PRIVATE cxx_std_20)
target_include_directories(MapObjectsTests PRIVATE "${CMAKE_SOURCE_DIR}/code")
target_compile_definitions(MapObjectsTests PRIVATE NOMINMAX)
target_compile_options(MapObjectsTests PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)
set_target_properties(MapObjectsTests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
add_test(NAME mapobjects COMMAND MapObjectsTests)

add_executable(MapSettingsTests
    "${CMAKE_CURRENT_SOURCE_DIR}/mapsettingstest.cpp"
    "${CMAKE_SOURCE_DIR}/code/mapsettings.cpp"
    "${CMAKE_SOURCE_DIR}/code/mapland.cpp"
    "${CMAKE_SOURCE_DIR}/code/maplogic.cpp"
    "${CMAKE_SOURCE_DIR}/code/mapcatalog.cpp"
    "${CMAKE_SOURCE_DIR}/code/maprefs.cpp"
    "${CMAKE_SOURCE_DIR}/code/mapname.cpp"
    "${CMAKE_SOURCE_DIR}/code/maptext.cpp"
)
target_compile_features(MapSettingsTests PRIVATE cxx_std_20)
target_include_directories(MapSettingsTests PRIVATE "${CMAKE_SOURCE_DIR}/code")
target_compile_definitions(MapSettingsTests PRIVATE NOMINMAX)
target_compile_options(MapSettingsTests PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)
set_target_properties(MapSettingsTests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
add_test(NAME mapsettings COMMAND MapSettingsTests)
