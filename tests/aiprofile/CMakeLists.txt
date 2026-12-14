add_executable(aiprofiletest aiprofiletest.cpp)
target_include_directories(aiprofiletest PRIVATE ${CMAKE_SOURCE_DIR}/code)
set_target_properties(aiprofiletest PROPERTIES FOLDER "Tests")
add_test(NAME aiprofile COMMAND aiprofiletest)
