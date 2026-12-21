add_executable(TibOverlayTest
    "${CMAKE_CURRENT_SOURCE_DIR}/tiboverlaytest.cpp"
)

target_compile_features(TibOverlayTest PRIVATE cxx_std_20)

target_include_directories(TibOverlayTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TibOverlayTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME tiboverlay COMMAND TibOverlayTest)
