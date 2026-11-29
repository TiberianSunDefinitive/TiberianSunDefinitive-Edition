add_executable(SlotOrderTest
    "${CMAKE_CURRENT_SOURCE_DIR}/slotordertest.cpp"
)

target_compile_features(SlotOrderTest PRIVATE cxx_std_20)

target_include_directories(SlotOrderTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SlotOrderTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME slotorder COMMAND SlotOrderTest)
