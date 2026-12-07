add_executable(MapFixTest
    mapfix_test.cpp
)

target_include_directories(MapFixTest PRIVATE
    ${CMAKE_SOURCE_DIR}/code
)

target_link_libraries(MapFixTest PRIVATE
    lzo
)

set_target_properties(MapFixTest PROPERTIES
    FOLDER "Tests"
)

add_test(NAME mapfix COMMAND MapFixTest)
