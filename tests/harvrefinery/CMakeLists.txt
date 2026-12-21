add_executable(HarvRefineryTest
    "${CMAKE_CURRENT_SOURCE_DIR}/harvrefinerytest.cpp"
)

target_compile_features(HarvRefineryTest PRIVATE cxx_std_20)

target_include_directories(HarvRefineryTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(HarvRefineryTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME harvrefinery COMMAND HarvRefineryTest)
