add_executable(FactoryFilterTest
    "${CMAKE_CURRENT_SOURCE_DIR}/factoryfiltertest.cpp"
)

target_compile_features(FactoryFilterTest PRIVATE cxx_std_20)

target_include_directories(FactoryFilterTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(FactoryFilterTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME factoryfilter COMMAND FactoryFilterTest)
