add_executable(MapTabsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/maptabstest.cpp"
)

target_compile_features(MapTabsTest PRIVATE cxx_std_20)

target_include_directories(MapTabsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(MapTabsTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME maptabs COMMAND MapTabsTest)
