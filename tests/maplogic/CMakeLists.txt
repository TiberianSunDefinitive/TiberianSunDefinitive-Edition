add_executable(MapLogicTests
    "${CMAKE_CURRENT_SOURCE_DIR}/maplogictest.cpp"
    "${CMAKE_SOURCE_DIR}/code/maptext.cpp"
    "${CMAKE_SOURCE_DIR}/code/mapcatalog.cpp"
    "${CMAKE_SOURCE_DIR}/code/maplogic.cpp"
    "${CMAKE_SOURCE_DIR}/code/maprefs.cpp"
)
target_compile_features(MapLogicTests PRIVATE cxx_std_20)
target_include_directories(MapLogicTests PRIVATE "${CMAKE_SOURCE_DIR}/code")
target_compile_definitions(MapLogicTests PRIVATE NOMINMAX)
target_compile_options(MapLogicTests PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)
set_target_properties(MapLogicTests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
add_test(NAME maplogic COMMAND MapLogicTests)
