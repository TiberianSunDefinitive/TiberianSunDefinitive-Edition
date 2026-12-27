add_executable(RmgOpenTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgopentest.cpp"
)

target_compile_features(RmgOpenTest PRIVATE cxx_std_20)

target_include_directories(RmgOpenTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RmgOpenTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgopen COMMAND RmgOpenTest)
