add_executable(OverlayPackTest
    "${CMAKE_CURRENT_SOURCE_DIR}/overlaypacktest.cpp"
)

target_compile_features(OverlayPackTest PRIVATE cxx_std_20)

target_include_directories(OverlayPackTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(OverlayPackTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME overlaypack COMMAND OverlayPackTest)
