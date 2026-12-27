
add_executable(InfantryFramesTest
    "${CMAKE_CURRENT_SOURCE_DIR}/infantryframestest.cpp"
)

target_compile_features(InfantryFramesTest PRIVATE cxx_std_20)

target_include_directories(InfantryFramesTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(InfantryFramesTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME infantryframes COMMAND InfantryFramesTest)
