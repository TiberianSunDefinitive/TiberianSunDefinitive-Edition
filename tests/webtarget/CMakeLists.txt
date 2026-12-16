add_executable(WebTargetTest
    "${CMAKE_CURRENT_SOURCE_DIR}/webtargettest.cpp"
)

target_compile_features(WebTargetTest PRIVATE cxx_std_20)

target_include_directories(WebTargetTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(WebTargetTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME webtarget COMMAND WebTargetTest)
