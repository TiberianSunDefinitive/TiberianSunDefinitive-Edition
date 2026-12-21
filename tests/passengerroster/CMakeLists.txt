add_executable(passengerrostertest passengerrostertest.cpp)

target_include_directories(passengerrostertest PRIVATE
    ${CMAKE_SOURCE_DIR}/code
)

add_test(NAME passengerroster COMMAND passengerrostertest)
