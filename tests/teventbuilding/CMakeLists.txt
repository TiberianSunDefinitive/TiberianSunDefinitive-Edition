add_executable(TEventBuildingTest
    "${CMAKE_CURRENT_SOURCE_DIR}/teventbuilding_test.cpp"
)

target_compile_features(TEventBuildingTest PRIVATE cxx_std_20)

target_include_directories(TEventBuildingTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TEventBuildingTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME teventbuilding COMMAND TEventBuildingTest)
