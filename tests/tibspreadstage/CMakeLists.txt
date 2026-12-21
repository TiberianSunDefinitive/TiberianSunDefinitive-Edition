add_executable(TibSpreadStageTest
    "${CMAKE_CURRENT_SOURCE_DIR}/tibspreadstagetest.cpp"
)

target_compile_features(TibSpreadStageTest PRIVATE cxx_std_20)

target_include_directories(TibSpreadStageTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TibSpreadStageTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME tibspreadstage COMMAND TibSpreadStageTest)
