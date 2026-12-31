add_executable(RMGShoreFitTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgshorefittest.cpp"
)

target_compile_features(RMGShoreFitTest PRIVATE cxx_std_20)

target_include_directories(RMGShoreFitTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RMGShoreFitTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgshorefit COMMAND RMGShoreFitTest)
