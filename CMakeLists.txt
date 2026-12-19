cmake_minimum_required(VERSION 3.10)
project(ftree VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_executable(ftree src/ftree.cpp)

if(MSVC)
  target_compile_options(ftree PRIVATE /W4 /utf-8)
else()
  target_compile_options(ftree PRIVATE -Wall -Wextra -pedantic)
  # GCC < 9 ships std::filesystem in a separate library.
  if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 9)
    target_link_libraries(ftree PRIVATE stdc++fs)
  endif()
endif()

install(TARGETS ftree RUNTIME DESTINATION bin)
