add_executable(BuildingCoverTest
    "${CMAKE_CURRENT_SOURCE_DIR}/buildingcovertest.cpp"
)

target_compile_features(BuildingCoverTest PRIVATE cxx_std_20)

target_include_directories(BuildingCoverTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(BuildingCoverTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME buildingcover COMMAND BuildingCoverTest)
