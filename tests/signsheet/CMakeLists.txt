add_executable(SignSheetTest
    "${CMAKE_CURRENT_SOURCE_DIR}/signsheettest.cpp"
    "${CMAKE_SOURCE_DIR}/code/zstdfile.cpp"
)

target_compile_features(SignSheetTest PRIVATE cxx_std_20)

target_include_directories(SignSheetTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_link_libraries(SignSheetTest PRIVATE zstd)

set_target_properties(SignSheetTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME signsheet COMMAND SignSheetTest)
