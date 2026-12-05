cmake_minimum_required(VERSION 3.16)
project(MVM VERSION 1.0 LANGUAGES CXX)

# Стандарт C++20: собирается g++ >= 11, clang >= 14, Apple clang (Xcode 14+).
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Тип сборки" FORCE)
endif()

if(MSVC)
  add_compile_options(/W4 /utf-8)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# Ядро ВМ — статическая библиотека, её используют и CLI, и тесты.
file(GLOB MVM_CORE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)
list(REMOVE_ITEM MVM_CORE_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp)

add_library(mvm_core STATIC ${MVM_CORE_SOURCES})
target_include_directories(mvm_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

add_executable(mvm src/main.cpp)
target_link_libraries(mvm PRIVATE mvm_core)

# ---------------------------------------------------------------- тесты
enable_testing()
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/unit_tests.cpp)
  add_executable(unit_tests tests/unit_tests.cpp)
  target_link_libraries(unit_tests PRIVATE mvm_core)
  add_test(NAME unit_tests COMMAND unit_tests)
endif()

find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_examples.py)
  add_test(NAME examples
           COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_examples.py
                   $<TARGET_FILE:mvm> ${CMAKE_CURRENT_SOURCE_DIR}/examples)
endif()

# ---------------------------------------------------------------- документация
find_package(Doxygen)
if(DOXYGEN_FOUND)
  add_custom_target(docs
    COMMAND ${DOXYGEN_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/Doxyfile
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMENT "Генерация документации Doxygen в docs/html")
endif()
