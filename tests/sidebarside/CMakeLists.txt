add_executable(SidebarSideTest
    "${CMAKE_CURRENT_SOURCE_DIR}/sidebarsidetest.cpp"
)

target_compile_features(SidebarSideTest PRIVATE cxx_std_20)

target_include_directories(SidebarSideTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SidebarSideTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME sidebarside COMMAND SidebarSideTest)
