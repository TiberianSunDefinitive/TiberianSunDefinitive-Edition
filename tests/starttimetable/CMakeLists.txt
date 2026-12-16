add_executable(StartTimetable
    "${CMAKE_CURRENT_SOURCE_DIR}/starttimetabletest.cpp"
)

target_compile_features(StartTimetable PRIVATE cxx_std_20)

target_include_directories(StartTimetable PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(StartTimetable PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME starttimetable COMMAND StartTimetable)
