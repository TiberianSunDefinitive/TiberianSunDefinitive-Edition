add_executable(LutSlotsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/lutslotstest.cpp"
)

target_compile_features(LutSlotsTest PRIVATE cxx_std_20)

target_include_directories(LutSlotsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(LutSlotsTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME lutslots COMMAND LutSlotsTest)
