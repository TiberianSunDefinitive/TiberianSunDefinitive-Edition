# The motion library and the matrix it is built from are compiled into the harness; the file it
# reads is one in memory.
add_executable(MotLibTest
    "${CMAKE_CURRENT_SOURCE_DIR}/motlibtest.cpp"
    "${CMAKE_SOURCE_DIR}/code/motlib.cpp"
    "${CMAKE_SOURCE_DIR}/code/matrix3d.cpp"
)

target_compile_features(MotLibTest PRIVATE cxx_std_20)

target_include_directories(MotLibTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(MotLibTest PRIVATE WIN32 _WINDOWS _MBCS NOMINMAX)

target_compile_options(MotLibTest PRIVATE
    $<$<CONFIG:Debug>:/MTd /EHsc /Zc:__cplusplus>
    $<$<CONFIG:Release>:/MT /EHsc /Zc:__cplusplus>
)

set_target_properties(MotLibTest PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME motlib COMMAND MotLibTest)
