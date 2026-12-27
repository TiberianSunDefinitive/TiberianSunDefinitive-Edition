add_executable(LeaveRubbleTest
    "${CMAKE_CURRENT_SOURCE_DIR}/leaverubbletest.cpp"
)

target_compile_features(LeaveRubbleTest PRIVATE cxx_std_20)

target_include_directories(LeaveRubbleTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(LeaveRubbleTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME leaverubble COMMAND LeaveRubbleTest)
