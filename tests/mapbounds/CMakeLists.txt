add_executable(MapBoundsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/mapboundstest.cpp"
)

target_compile_features(MapBoundsTest PRIVATE cxx_std_20)

target_include_directories(MapBoundsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(MapBoundsTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME mapbounds COMMAND MapBoundsTest)
