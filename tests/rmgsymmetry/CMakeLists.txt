
add_executable(RmgSymmetry
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgsymmetrytest.cpp"
)

target_compile_features(RmgSymmetry PRIVATE cxx_std_20)

target_include_directories(RmgSymmetry PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RmgSymmetry PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgsymmetry COMMAND RmgSymmetry)
