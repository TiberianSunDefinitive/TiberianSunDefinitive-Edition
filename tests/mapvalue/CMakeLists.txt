add_executable(MapValueTests
    "${CMAKE_CURRENT_SOURCE_DIR}/mapvaluetest.cpp"
    "${CMAKE_SOURCE_DIR}/code/mapvalue.cpp"
    "${CMAKE_SOURCE_DIR}/code/mapcatalog.cpp"
    "${CMAKE_SOURCE_DIR}/code/maplogic.cpp"
    "${CMAKE_SOURCE_DIR}/code/maprefs.cpp"
    "${CMAKE_SOURCE_DIR}/code/maptext.cpp"
)
target_compile_features(MapValueTests PRIVATE cxx_std_20)
target_include_directories(MapValueTests PRIVATE "${CMAKE_SOURCE_DIR}/code")
target_compile_definitions(MapValueTests PRIVATE NOMINMAX)
target_compile_options(MapValueTests PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)
set_target_properties(MapValueTests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
add_test(NAME mapvalue COMMAND MapValueTests)
