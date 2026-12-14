add_executable(RMGHutTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rmghuttest.cpp"
)

target_compile_features(RMGHutTest PRIVATE cxx_std_20)

target_compile_definitions(RMGHutTest PRIVATE
    "OPENTS_SOURCE_DIR=\"${CMAKE_SOURCE_DIR}\""
)

target_include_directories(RMGHutTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RMGHutTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmghut COMMAND RMGHutTest)
