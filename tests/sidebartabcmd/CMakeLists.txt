add_executable(SidebarTabCmdTest
    "${CMAKE_CURRENT_SOURCE_DIR}/sidebartabcmdtest.cpp"
)

target_compile_features(SidebarTabCmdTest PRIVATE cxx_std_20)

target_include_directories(SidebarTabCmdTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SidebarTabCmdTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME sidebartabcmd COMMAND SidebarTabCmdTest)
