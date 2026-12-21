add_executable(SidebarHoverTest
    "${CMAKE_CURRENT_SOURCE_DIR}/sidebarhovertest.cpp"
)

target_compile_features(SidebarHoverTest PRIVATE cxx_std_20)

target_include_directories(SidebarHoverTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(SidebarHoverTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(SidebarHoverTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME sidebarhover COMMAND SidebarHoverTest)
