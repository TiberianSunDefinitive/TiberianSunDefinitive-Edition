add_executable(RepairPauseTest
    "${CMAKE_CURRENT_SOURCE_DIR}/repairpausetest.cpp"
)

target_compile_features(RepairPauseTest PRIVATE cxx_std_20)

target_include_directories(RepairPauseTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RepairPauseTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME repairpause COMMAND RepairPauseTest)
