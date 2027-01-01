# A Log panel for Qt Widgets. An application links LogPanel. A library that exports its targets takes the two sets
# of object files instead, so that it does not have to export another target.
find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets)

add_library(LogModelObjects OBJECT logModel.cpp)
target_compile_features(LogModelObjects PUBLIC cxx_std_17)
target_link_libraries(LogModelObjects PUBLIC Qt6::Core)

add_library(LogPanelObjects OBJECT logPanelWidget.cpp)
target_compile_features(LogPanelObjects PUBLIC cxx_std_17)
target_link_libraries(LogPanelObjects PUBLIC Qt6::Widgets)

set_target_properties(LogModelObjects LogPanelObjects PROPERTIES AUTOMOC ON)

add_library(LogPanel STATIC $<TARGET_OBJECTS:LogModelObjects> $<TARGET_OBJECTS:LogPanelObjects>)
target_include_directories(LogPanel PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/../..")
target_link_libraries(LogPanel PUBLIC Qt6::Widgets)
