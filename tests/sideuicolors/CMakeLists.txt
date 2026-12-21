add_executable(SideUIColorsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/sideuicolorstest.cpp"
)

target_compile_features(SideUIColorsTest PRIVATE cxx_std_20)

target_include_directories(SideUIColorsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(SideUIColorsTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(SideUIColorsTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME sideuicolors COMMAND SideUIColorsTest)
