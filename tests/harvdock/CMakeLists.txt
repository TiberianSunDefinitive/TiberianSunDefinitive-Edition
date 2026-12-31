add_executable(HarvDockTest
    "${CMAKE_CURRENT_SOURCE_DIR}/harvdocktest.cpp"
)

target_compile_features(HarvDockTest PRIVATE cxx_std_20)

target_include_directories(HarvDockTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(HarvDockTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME harvdock COMMAND HarvDockTest)
