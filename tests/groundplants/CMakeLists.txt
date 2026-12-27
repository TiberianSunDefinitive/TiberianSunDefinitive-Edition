add_executable(GroundPlantsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/groundplants_test.cpp"
)

target_compile_features(GroundPlantsTest PRIVATE cxx_std_20)

target_include_directories(GroundPlantsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(GroundPlantsTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME groundplants COMMAND GroundPlantsTest)
