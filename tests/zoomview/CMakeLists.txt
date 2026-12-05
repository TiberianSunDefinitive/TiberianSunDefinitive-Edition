
add_executable(ZoomViewTest
    "${CMAKE_CURRENT_SOURCE_DIR}/zoomviewtest.cpp"
)

target_compile_features(ZoomViewTest PRIVATE cxx_std_20)

target_include_directories(ZoomViewTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ZoomViewTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME zoomview COMMAND ZoomViewTest)
