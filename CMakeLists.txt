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

# Each source file's declarations live in the header next to it in src/. A public header in include/smartflow
# only includes <smartflow/detail/NAME.h>: in the build tree that forwards to the src/ header, and the install
# copies the src/ header there, so the installed SDK is self-contained.
set(smartflow_sdk_headers "${CMAKE_CURRENT_BINARY_DIR}/sdk-headers")
function(smartflow_public_header source_header)
  get_filename_component(header_name "${source_header}" NAME)
  file(GENERATE OUTPUT "${smartflow_sdk_headers}/smartflow/detail/${header_name}"
    CONTENT "#pragma once\n#include \"${CMAKE_CURRENT_SOURCE_DIR}/${source_header}\"\n")
  install(FILES "${source_header}" DESTINATION include/smartflow/detail)
endfunction()
foreach(flow_header IN ITEMS component componentStorage graphData pythonOperation stepRegistry validation)
  smartflow_public_header(src/flow/${flow_header}.h)
endforeach()
smartflow_public_header(src/flow/execution/runner.h)
smartflow_public_header(src/flow/persistence/workspaceData.h)
smartflow_public_header(src/flow/persistence/project.h)

add_library(Flow STATIC
  src/flow/component.cpp
  src/flow/componentDefinition.cpp
  src/flow/componentStorage.cpp
  src/flow/graphData.cpp
  src/flow/graphFlattening.cpp
  src/flow/graphView.cpp
  src/flow/internal.cpp
  src/flow/stepDescriptors.cpp
  src/flow/stepRegistry.cpp
  src/flow/persistence/componentLibrary.cpp
  src/flow/persistence/jsonFile.cpp
  src/flow/persistence/workspaceData.cpp
  src/flow/persistence/project.cpp
  src/flow/validation.cpp
  src/flow/execution/executionPlan.cpp
  src/flow/execution/resultCache.cpp
  src/flow/execution/runPreviews.cpp
  src/flow/execution/runScheduler.cpp
  src/flow/execution/runSession.cpp
  src/flow/execution/runWorkers.cpp
  src/flow/execution/runner.cpp
  src/flow/execution/runnerReport.cpp
  src/flow/pythonOperation.cpp)
target_include_directories(Flow PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<BUILD_INTERFACE:${smartflow_sdk_headers}>
  $<INSTALL_INTERFACE:include>)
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

add_library(WorkspaceStateObjects OBJECT
  src/workspace/cardGeometry.cpp
  src/workspace/graphEdits.cpp
  src/workspace/workspaceState.h
  src/workspace/workspaceState.cpp
  src/workspace/workspaceEditing.cpp
  src/workspace/workspaceHistory.cpp
  src/workspace/workspaceComponentCommands.cpp
  src/workspace/workspaceFiles.cpp
  src/workspace/workspaceRecovery.cpp
  src/workspace/workspaceWorkflowLibrary.cpp
  src/workspace/workspaceExecution.cpp
  src/workspace/workspaceHelpers.cpp)
set_target_properties(WorkspaceStateObjects PROPERTIES AUTOMOC ON)
target_link_libraries(WorkspaceStateObjects PRIVATE Flow Qt6::Core Qt6::Concurrent)

smartflow_public_header(src/workspace/ui/workflowWorkspaceWidget.h)
add_library(WorkflowWorkspaceWidget STATIC
  $<TARGET_OBJECTS:WorkspaceStateObjects>
  src/workspace/ui/canvasScene.cpp
  src/workspace/ui/componentDialog.cpp
  src/workspace/ui/displayText.cpp
  src/workspace/ui/parameterForm.cpp
  src/workspace/ui/workflowWorkspaceWidget.h
  src/workspace/ui/workflowWorkspaceWidget.cpp
  src/workspace/ui/workspaceBannerWidget.cpp
  src/workspace/ui/workspaceFileDialogs.cpp
  src/workspace/ui/workspaceDock.cpp
  src/workspace/ui/workspaceGraphPanel.cpp
  src/workspace/ui/workspaceToolbar.cpp
  src/workspace/ui/workspaceRunSettings.cpp
  src/workspace/ui/workspaceUi.cpp
  src/workspace/ui/workspaceComponents.cpp
  src/workspace/ui/workspaceUse.cpp
  src/workspace/ui/workspaceViewer.cpp
  src/workspace/ui/gantt.cpp
  src/workspace/ui/inspection.cpp
  src/workspace/ui/canvasWidget.cpp)
set_target_properties(WorkflowWorkspaceWidget PROPERTIES AUTOMOC ON)
target_link_libraries(WorkflowWorkspaceWidget PUBLIC Flow Qt6::Widgets PRIVATE Qt6::Concurrent)
install(TARGETS WorkflowWorkspaceWidget EXPORT SmartFlowWidgetTargets ARCHIVE DESTINATION lib)
install(EXPORT SmartFlowWidgetTargets NAMESPACE SmartFlow:: DESTINATION lib/cmake/SmartFlow)
add_library(Runtime STATIC src/runtime/runtime.cpp)
target_include_directories(Runtime PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/runtime")
target_link_libraries(Runtime PUBLIC Flow)
add_library(Demo STATIC src/app/demo/demo.cpp src/app/demo/imageDemo.cpp)
target_include_directories(Demo PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/app/demo")
target_link_libraries(Demo PUBLIC Flow Qt6::Gui PRIVATE Runtime)
# The desktop app's widgets and options, shared by smartflow-sandbox and the workspace test.
add_library(DesktopWidgets STATIC src/app/desktop/desktopOptions.cpp src/app/desktop/imageViewerWidget.cpp
  src/app/desktop/imagePreviewWidget.cpp)
target_include_directories(DesktopWidgets PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/app/desktop")
target_link_libraries(DesktopWidgets PUBLIC Demo WorkflowWorkspaceWidget PRIVATE Qt6::Concurrent)
qt_add_executable(smartflow-sandbox src/app/desktop/main.cpp src/app/desktop/desktopApplication.cpp
  src/app/demo/desktopDemo.cpp)
set_target_properties(smartflow-sandbox PROPERTIES WIN32_EXECUTABLE TRUE)
qt_add_resources(smartflow-sandbox app_icons
  PREFIX "/icons" BASE "resources/icons" FILES resources/icons/smartflow.png)
if(WIN32)
  target_sources(smartflow-sandbox PRIVATE resources/smartflow.rc)
  target_include_directories(smartflow-sandbox PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/resources")
endif()
target_link_libraries(smartflow-sandbox PRIVATE DesktopWidgets Runtime)
add_executable(smartflow-run src/app/runner/main.cpp src/app/runner/runnerRequest.cpp)
target_link_libraries(smartflow-run PRIVATE Demo Runtime)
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
set(runtime_recipe "${CMAKE_CURRENT_SOURCE_DIR}/cmake/package_python.py")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${runtime_recipe}")
file(SHA256 "${runtime_recipe}" runtime_recipe_hash)
file(REAL_PATH "${Python3_EXECUTABLE}" runtime_interpreter)
string(SHA256 runtime_generation "${runtime_interpreter}|${Python3_VERSION}|${runtime_recipe_hash}")
set(runtime_key "${CMAKE_CURRENT_BINARY_DIR}/python-runtime.key")
file(GENERATE OUTPUT "${runtime_key}" CONTENT "${runtime_generation}\n")
add_custom_command(OUTPUT "${runtime_dir}/.stamp"
  COMMAND "${Python3_EXECUTABLE}" -B "${runtime_recipe}" "${CMAKE_CURRENT_BINARY_DIR}" "${runtime_generation}"
  DEPENDS "${runtime_recipe}" "${runtime_key}" "${Python3_EXECUTABLE}" VERBATIM)
add_custom_target(python-runtime DEPENDS "${runtime_dir}/.stamp")
add_dependencies(Runtime python-runtime)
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
  add_executable(workspace-state-test tests/workspaceState.cpp $<TARGET_OBJECTS:WorkspaceStateObjects>)
  set_target_properties(workspace-state-test PROPERTIES AUTOMOC ON)
  target_link_libraries(workspace-state-test PRIVATE Flow Qt6::Concurrent Qt6::Test)
  add_test(NAME workspace-state COMMAND workspace-state-test -o -,txt)
  add_executable(workspace-test
    tests/workspace/main.cpp
    tests/workspace/support.cpp
    tests/workspace/canvas.cpp
    tests/workspace/components.cpp
    tests/workspace/desktopWidgets.cpp
    tests/workspace/documents.cpp
    tests/workspace/hostLifetime.cpp
    tests/workspace/inspector.cpp
    tests/workspace/recovery.cpp
    tests/workspace/runs.cpp
    tests/workspace/useMode.cpp)
  set_target_properties(workspace-test PROPERTIES AUTOMOC ON)
  target_link_libraries(workspace-test PRIVATE DesktopWidgets Qt6::Test)
  target_compile_definitions(workspace-test PRIVATE FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures" PYTHON="${Python3_EXECUTABLE}")
  add_test(NAME workspace COMMAND workspace-test -platform offscreen -o -,txt)
  add_test(NAME python-host COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_python_host.py" "${CMAKE_CURRENT_BINARY_DIR}" --runner $<TARGET_FILE:smartflow-run>)
  add_test(NAME cpp-headers COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_cpp_headers.py")
  add_test(NAME boundaries COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_boundaries.py" --qmake "${qmake}")
  set_tests_properties(core workspace-state workspace python-host PROPERTIES ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${qt_bin}" TIMEOUT 180)
endif()
