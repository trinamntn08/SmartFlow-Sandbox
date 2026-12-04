cmake_minimum_required(VERSION 3.23)
project(SmartFlowSandbox VERSION 1.0.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
  add_compile_options(/utf-8 /permissive-)
endif()
find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets Concurrent)
find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
include(CTest)
include(CMakePackageConfigHelpers)

add_library(Flow STATIC
  src/flow/component.cpp
  src/flow/document.cpp
  src/flow/project.cpp
  src/flow/validation.cpp
  src/flow/runner.cpp
  src/flow/runnerReport.cpp
  src/flow/pythonOperation.cpp)
target_include_directories(Flow PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include> $<INSTALL_INTERFACE:include>)
target_compile_features(Flow PUBLIC cxx_std_17)
target_link_libraries(Flow PUBLIC Qt6::Core)
install(TARGETS Flow EXPORT SmartFlowTargets ARCHIVE DESTINATION lib)
install(DIRECTORY include/ DESTINATION include)
install(EXPORT SmartFlowTargets NAMESPACE SmartFlow:: DESTINATION lib/cmake/SmartFlow)
configure_package_config_file(cmake/SmartFlowConfig.cmake.in SmartFlowConfig.cmake INSTALL_DESTINATION lib/cmake/SmartFlow)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/SmartFlowConfig.cmake" DESTINATION lib/cmake/SmartFlow)
if(BUILD_TESTING)
  add_executable(core-test tests/core.cpp)
  target_link_libraries(core-test PRIVATE Flow)
  target_compile_definitions(core-test PRIVATE FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
  add_test(NAME core COMMAND core-test)
endif()

add_library(Editor STATIC
  include/smartflow/editor.h
  src/editor/editor.cpp
  src/editor/editorDocument.cpp
  src/editor/editorComponents.cpp
  src/editor/editorFiles.cpp
  src/editor/editorExecution.cpp
  src/editor/workspace.cpp
  src/editor/workspaceComponents.cpp
  src/editor/workspaceUse.cpp
  src/editor/gantt/gantt.cpp
  src/editor/inspection.cpp
  src/editor/canvas.cpp)
set_target_properties(Editor PROPERTIES AUTOMOC ON)
target_link_libraries(Editor PUBLIC Flow Qt6::Widgets PRIVATE Qt6::Concurrent)
install(TARGETS Editor EXPORT SmartFlowTargets ARCHIVE DESTINATION lib)
add_library(Demo STATIC src/app/demo/demo.cpp src/app/demo/imageDemo.cpp)
target_include_directories(Demo PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/app/demo")
target_link_libraries(Demo PUBLIC Flow PRIVATE Qt6::Gui)
qt_add_executable(smartflow-sandbox src/app/desktop/main.cpp src/app/desktop/imageViewer.cpp
  src/app/desktop/imagePreview.cpp)
set_target_properties(smartflow-sandbox PROPERTIES WIN32_EXECUTABLE TRUE)
qt_add_resources(smartflow-sandbox app_icons
  PREFIX "/icons" BASE "resources/icons" FILES resources/icons/smartflow.png)
if(WIN32)
  target_sources(smartflow-sandbox PRIVATE resources/smartflow.rc)
  target_include_directories(smartflow-sandbox PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/resources")
endif()
target_link_libraries(smartflow-sandbox PRIVATE Demo Editor Qt6::Concurrent)
add_executable(smartflow-run src/app/runner/main.cpp)
target_link_libraries(smartflow-run PRIVATE Demo)
install(TARGETS smartflow-sandbox smartflow-run RUNTIME DESTINATION bin)
set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION bin)
include(InstallRequiredSystemLibraries)
install(FILES README.md DESTINATION .)
install(DIRECTORY docs/ DESTINATION docs)
install(DIRECTORY tests/fixtures DESTINATION tests)
install(FILES tests/desktop.py tests/test_python_host.py DESTINATION tests)
install(DIRECTORY python/ DESTINATION python PATTERN "__pycache__" EXCLUDE)
install(DIRECTORY examples/ DESTINATION examples PATTERN "__pycache__" EXCLUDE)
set(runtime_dir "${CMAKE_CURRENT_BINARY_DIR}/libexec/python")
add_custom_command(OUTPUT "${runtime_dir}/.stamp"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/package_python.py" "${runtime_dir}"
  COMMAND "${CMAKE_COMMAND}" -E touch "${runtime_dir}/.stamp"
  DEPENDS cmake/package_python.py "${Python3_EXECUTABLE}" VERBATIM)
add_custom_target(python-runtime DEPENDS "${runtime_dir}/.stamp")
add_dependencies(Demo python-runtime)
install(DIRECTORY "${runtime_dir}/" DESTINATION libexec/python PATTERN ".stamp" EXCLUDE)
foreach(asset IN ITEMS python/smartflow/worker.py python/smartflow/__init__.py
    examples/scale.py examples/python_host.py examples/number.graph.json examples/number.workspace.json
    examples/number.project.json examples/component.project.json
    examples/scale-twice.component.json examples/image-contours.graph.json)
  configure_file("${asset}" "${CMAKE_CURRENT_BINARY_DIR}/${asset}" COPYONLY)
endforeach()
if(NOT CMAKE_CONFIGURATION_TYPES)
  set_target_properties(smartflow-sandbox smartflow-run PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
endif()
get_target_property(qmake Qt6::qmake IMPORTED_LOCATION)
get_filename_component(qt_bin "${qmake}" DIRECTORY)
find_program(deployqt windeployqt HINTS "${qt_bin}" REQUIRED)
install(CODE "execute_process(COMMAND \"${deployqt}\" --release --no-translations --no-opengl-sw --no-system-d3d-compiler \"\${CMAKE_INSTALL_PREFIX}/bin/smartflow-sandbox.exe\" COMMAND_ERROR_IS_FATAL ANY)")
if(BUILD_TESTING)
  find_package(Qt6 REQUIRED COMPONENTS Test)
  add_executable(editor-test tests/editor.cpp)
  set_target_properties(editor-test PROPERTIES AUTOMOC ON)
  target_link_libraries(editor-test PRIVATE Editor Qt6::Test)
  target_compile_definitions(editor-test PRIVATE FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures" PYTHON="${Python3_EXECUTABLE}")
  add_test(NAME editor COMMAND editor-test -platform offscreen -o -,txt)
  add_test(NAME python-host COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_python_host.py" "${CMAKE_CURRENT_BINARY_DIR}" --runner $<TARGET_FILE:smartflow-run>)
  add_test(NAME cpp-headers COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_cpp_headers.py")
  set_tests_properties(core editor python-host PROPERTIES ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${qt_bin}" TIMEOUT 180)
endif()
