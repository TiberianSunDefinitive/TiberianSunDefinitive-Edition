add_executable(BaseDefenceTest
    "${CMAKE_CURRENT_SOURCE_DIR}/basedefencetest.cpp"
)

target_compile_features(BaseDefenceTest PRIVATE cxx_std_20)

target_include_directories(BaseDefenceTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(BaseDefenceTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME basedefence COMMAND BaseDefenceTest)
