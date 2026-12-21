add_executable(AIHarvCountTest
    "${CMAKE_CURRENT_SOURCE_DIR}/aiharvcounttest.cpp"
)

target_compile_features(AIHarvCountTest PRIVATE cxx_std_20)

target_include_directories(AIHarvCountTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AIHarvCountTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME aiharvcount COMMAND AIHarvCountTest)
