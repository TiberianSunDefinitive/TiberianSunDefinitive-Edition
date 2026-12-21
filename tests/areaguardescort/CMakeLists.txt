add_executable(AreaGuardEscortTest
    "${CMAKE_CURRENT_SOURCE_DIR}/areaguardescorttest.cpp"
)

target_compile_features(AreaGuardEscortTest PRIVATE cxx_std_20)

target_include_directories(AreaGuardEscortTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(AreaGuardEscortTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME areaguardescort COMMAND AreaGuardEscortTest)
