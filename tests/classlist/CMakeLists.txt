# The list of the game's own classes, compiled straight into the harness with the logger it reports
# to and the class and interface identifiers it uses.
add_executable(ClassListTest
    "${CMAKE_CURRENT_SOURCE_DIR}/classlisttest.cpp"
    "${CMAKE_SOURCE_DIR}/code/classlist.cpp"
    "${CMAKE_SOURCE_DIR}/code/dbgprint.cpp"
    "${CMAKE_SOURCE_DIR}/code/iloco_i.c"
    "${CMAKE_SOURCE_DIR}/code/ilocos_i.c"
)

target_compile_features(ClassListTest PRIVATE cxx_std_20)

target_include_directories(ClassListTest PRIVATE "${CMAKE_SOURCE_DIR}/code" ${OPENTS_GENERATED_DIR})
add_dependencies(ClassListTest OpenTSBuildStamp)
target_compile_definitions(ClassListTest PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(ClassListTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

target_link_libraries(ClassListTest PRIVATE ole32 oleaut32 uuid kernel32 shell32 user32)

set_target_properties(ClassListTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME classlist COMMAND ClassListTest)
