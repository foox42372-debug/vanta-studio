cmake_minimum_required(VERSION 3.20)
project(VantaStudio VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(vanta_core_tests tests/test_core.cpp)
target_include_directories(vanta_core_tests PRIVATE core)
enable_testing()
add_test(NAME core COMMAND vanta_core_tests)

# Die App braucht Windows, Qt 6, die libobs-Quellen (Header) und eine obs.lib.
if(DEFINED OBS_SOURCE_DIR)
  find_package(Qt6 REQUIRED COMPONENTS Widgets)
  add_executable(VantaStudio WIN32 app/main.cpp)
  target_include_directories(VantaStudio PRIVATE core cmake "${OBS_SOURCE_DIR}/libobs")
  target_compile_definitions(VantaStudio PRIVATE NOMINMAX _USE_MATH_DEFINES)
  target_compile_options(VantaStudio PRIVATE /utf-8)
  target_link_libraries(VantaStudio PRIVATE Qt6::Widgets "${OBS_LIB}" crypt32)
endif()
