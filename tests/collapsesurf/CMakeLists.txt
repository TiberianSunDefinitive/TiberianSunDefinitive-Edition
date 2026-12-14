add_executable(CollapseSurfTest
    "${CMAKE_CURRENT_SOURCE_DIR}/collapsesurf_test.cpp"
)

target_compile_features(CollapseSurfTest PRIVATE cxx_std_20)

target_include_directories(CollapseSurfTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(CollapseSurfTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME collapsesurf COMMAND CollapseSurfTest)
