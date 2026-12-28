# A self-contained logging module. Another project can copy this folder and call add_subdirectory() on it.
# Headers are included as <applog/NAME.h>.
find_package(Qt6 6.5 REQUIRED COMPONENTS Core)

add_library(AppLog STATIC
  event.cpp
  logCleanup.cpp
  logTail.cpp
  logWriter.cpp
  redaction.cpp
  session.cpp)
target_include_directories(AppLog PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_compile_features(AppLog PUBLIC cxx_std_17)
# Qt leaves the file, line and function out of Release messages without this definition.
target_compile_definitions(AppLog PUBLIC QT_MESSAGELOGCONTEXT)
target_link_libraries(AppLog PUBLIC Qt6::Core)
