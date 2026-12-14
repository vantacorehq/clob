cmake_minimum_required(VERSION 3.16)
project(clob_package_consumer LANGUAGES CXX)

find_package(clob 0.1 CONFIG REQUIRED)

add_executable(clob_package_consumer main.cpp)
target_link_libraries(clob_package_consumer PRIVATE clob::clob)
