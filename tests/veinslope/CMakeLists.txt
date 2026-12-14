add_executable(VeinSlopeTest
    "${CMAKE_CURRENT_SOURCE_DIR}/veinslope_test.cpp"
)

target_compile_features(VeinSlopeTest PRIVATE cxx_std_20)

target_include_directories(VeinSlopeTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(VeinSlopeTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME veinslope COMMAND VeinSlopeTest)
