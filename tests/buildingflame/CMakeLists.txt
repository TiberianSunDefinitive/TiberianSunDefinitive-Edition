add_executable(BuildingFlameTest
    "${CMAKE_CURRENT_SOURCE_DIR}/buildingflametest.cpp"
)

target_compile_features(BuildingFlameTest PRIVATE cxx_std_20)

target_include_directories(BuildingFlameTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(BuildingFlameTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME buildingflame COMMAND BuildingFlameTest)
