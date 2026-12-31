add_executable(SetDownTurnTest
    "${CMAKE_CURRENT_SOURCE_DIR}/setdownturntest.cpp"
)

target_compile_features(SetDownTurnTest PRIVATE cxx_std_20)

target_include_directories(SetDownTurnTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SetDownTurnTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME setdownturn COMMAND SetDownTurnTest)
