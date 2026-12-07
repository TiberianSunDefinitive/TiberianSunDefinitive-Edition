add_executable(UndeployMoveTest
    "${CMAKE_CURRENT_SOURCE_DIR}/undeploymovetest.cpp"
)

target_compile_features(UndeployMoveTest PRIVATE cxx_std_20)

target_include_directories(UndeployMoveTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(UndeployMoveTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(UndeployMoveTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME undeploymove COMMAND UndeployMoveTest)
