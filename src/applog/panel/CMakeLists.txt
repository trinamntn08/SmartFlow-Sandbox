# A Log panel for Qt Widgets. An application links AppLogPanel. A library that exports its targets takes the two sets
# of object files instead, so that it does not have to export another target.
find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets)

add_library(AppLogModelObjects OBJECT logModel.cpp)
target_compile_features(AppLogModelObjects PUBLIC cxx_std_17)
target_link_libraries(AppLogModelObjects PUBLIC Qt6::Core)

add_library(AppLogPanelObjects OBJECT logPanelWidget.cpp)
target_compile_features(AppLogPanelObjects PUBLIC cxx_std_17)
target_link_libraries(AppLogPanelObjects PUBLIC Qt6::Widgets)

set_target_properties(AppLogModelObjects AppLogPanelObjects PROPERTIES AUTOMOC ON)

add_library(AppLogPanel STATIC $<TARGET_OBJECTS:AppLogModelObjects> $<TARGET_OBJECTS:AppLogPanelObjects>)
target_include_directories(AppLogPanel PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/../..")
target_link_libraries(AppLogPanel PUBLIC Qt6::Widgets)
