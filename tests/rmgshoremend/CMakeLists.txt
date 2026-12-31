add_executable(RMGShoreMendTest
    "${CMAKE_CURRENT_SOURCE_DIR}/rmgshoremendtest.cpp"
)

target_compile_features(RMGShoreMendTest PRIVATE cxx_std_20)

target_include_directories(RMGShoreMendTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RMGShoreMendTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME rmgshoremend COMMAND RMGShoreMendTest)
