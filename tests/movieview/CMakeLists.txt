add_executable(MovieViewTest main.cpp)
target_include_directories(MovieViewTest PRIVATE "${CMAKE_SOURCE_DIR}/code")
target_compile_features(MovieViewTest PRIVATE cxx_std_20)
add_test(NAME movieview COMMAND MovieViewTest)
