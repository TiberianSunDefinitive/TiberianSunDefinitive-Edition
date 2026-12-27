add_executable(RmgPlaced
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgplacedtest.cpp"
)

target_compile_features(RmgPlaced PRIVATE cxx_std_20)

target_include_directories(RmgPlaced PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RmgPlaced PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgplaced COMMAND RmgPlaced)
