
add_executable(RmgSaveName
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgsavenametest.cpp"
)

target_compile_features(RmgSaveName PRIVATE cxx_std_20)

target_include_directories(RmgSaveName PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RmgSaveName PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgsavename COMMAND RmgSaveName)
