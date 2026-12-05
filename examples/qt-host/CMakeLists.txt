cmake_minimum_required(VERSION 3.21)
project(EmbeddedFlow LANGUAGES CXX)
find_package(SmartFlow CONFIG REQUIRED)
add_executable(embedded-flow main.cpp)
target_link_libraries(embedded-flow PRIVATE SmartFlow::WorkflowWorkspaceWidget)

