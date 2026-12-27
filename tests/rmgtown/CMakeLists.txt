add_executable(RMGTownTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgtowntest.cpp"
)

target_compile_features(RMGTownTest PRIVATE cxx_std_20)

target_include_directories(RMGTownTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RMGTownTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgtown COMMAND RMGTownTest)
