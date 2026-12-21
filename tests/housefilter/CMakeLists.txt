add_executable(HouseFilterTest
    "${CMAKE_CURRENT_SOURCE_DIR}/housefiltertest.cpp"
)

target_compile_features(HouseFilterTest PRIVATE cxx_std_20)

target_include_directories(HouseFilterTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(HouseFilterTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME housefilter COMMAND HouseFilterTest)
