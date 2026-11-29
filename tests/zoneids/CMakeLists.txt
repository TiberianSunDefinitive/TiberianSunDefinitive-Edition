add_executable(ZoneIdsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/zoneidstest.cpp"
)

target_compile_features(ZoneIdsTest PRIVATE cxx_std_20)

target_include_directories(ZoneIdsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ZoneIdsTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME zoneids COMMAND ZoneIdsTest)
