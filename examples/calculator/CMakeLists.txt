cmake_minimum_required(VERSION 3.16)
project(calculator LANGUAGES CXX)

add_executable(calculator src/main.cpp)
target_include_directories(calculator PRIVATE include)
target_compile_features(calculator PRIVATE cxx_std_17)

enable_testing()
add_test(NAME average COMMAND calculator 12 15 18)
set_tests_properties(average PROPERTIES PASS_REGULAR_EXPRESSION "^15")
add_test(NAME empty COMMAND calculator)
set_tests_properties(empty PROPERTIES PASS_REGULAR_EXPRESSION "Нет измерений")
add_test(NAME invalid COMMAND calculator 2 4x)
set_tests_properties(invalid PROPERTIES WILL_FAIL TRUE)
