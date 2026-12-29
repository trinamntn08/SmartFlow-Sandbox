cmake_minimum_required(VERSION 3.23)
project(SmartFlowSandbox VERSION 1.0.0 LANGUAGES CXX)
if(NOT WIN32 AND NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
  message(FATAL_ERROR "SmartFlow Sandbox supports Windows and Linux. Target: ${CMAKE_SYSTEM_NAME}")
endif()

# === Settings for every target in this build. Host projects do not receive them. ===

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
  add_compile_options(/W4) # Qt adds /utf-8 and /permissive- to every target that uses it
endif()
# Without this, Qt leaves the source file, line and function out of Release log messages.
add_compile_definitions(QT_MESSAGELOGCONTEXT)

# The programs look for python/ and libexec/ one folder above their own. Visual Studio generators add a folder per
# configuration, such as Release. Other generators get bin.
if(NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin")
endif()

# === Dependencies ===

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets Concurrent)
find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)
include(CTest)                          # defines BUILD_TESTING
include(CMakePackageConfigHelpers)
qt_standard_project_setup(REQUIRES 6.5) # turns on AUTOMOC
if(WIN32)
  include(cmake/PythonRuntime.cmake)
else()
  # The Linux build uses the selected interpreter. The install uses python3 on PATH.
  set(build_python_dir "${PROJECT_BINARY_DIR}/libexec/python")
  file(MAKE_DIRECTORY "${build_python_dir}")
  file(CREATE_LINK "${Python3_EXECUTABLE}" "${build_python_dir}/python3" SYMBOLIC)
endif()

# === Logging ===

# Only opt-in builds fetch the crash handler. Session logging works independently.
option(SMARTFLOW_CRASH_REPORTS "Save a local crash dump when the desktop app crashes" OFF)
if(SMARTFLOW_CRASH_REPORTS AND MSVC)
  # Debug information in Release too. Without it a crash dump shows wrong names for private functions. Only targets
  # that are added after this line get it.
  add_compile_options($<$<CONFIG:Release>:/Z7>)
endif()

# The logging module knows nothing about SmartFlow and is not part of the SDK. Only the desktop app writes a log file.
# The workspace widget shares the Log table and panel.
add_subdirectory(src/applog)
add_subdirectory(src/applog/panel)
if(SMARTFLOW_CRASH_REPORTS)
  add_subdirectory(src/applog/crash)
endif()

# === SDK: the libraries that host projects link to ===

# Each source file's declarations live in the header next to it in src/. A public header in include/smartflow
# only includes <smartflow/detail/NAME.h>: in the build tree that forwards to the src/ header, and the install
# copies the src/ header there, so the installed SDK is self-contained.
# tools/check_cpp_headers.py reads the calls below as text, so keep them in this file and in this form.
set(smartflow_sdk_headers "${PROJECT_BINARY_DIR}/sdk-headers")
function(smartflow_public_header source_header)
  get_filename_component(header_name "${source_header}" NAME)
  file(GENERATE OUTPUT "${smartflow_sdk_headers}/smartflow/detail/${header_name}"
    CONTENT "#pragma once\n#include \"${PROJECT_SOURCE_DIR}/${source_header}\"\n")
  install(FILES "${source_header}" DESTINATION include/smartflow/detail)
endfunction()
foreach(flow_header IN ITEMS component componentStorage graphData processOperation pythonOperation stepRegistry validation)
  smartflow_public_header(src/flow/${flow_header}.h)
endforeach()
smartflow_public_header(src/flow/execution/runner.h)
smartflow_public_header(src/flow/execution/portableRun.h)
smartflow_public_header(src/flow/persistence/workspaceData.h)
smartflow_public_header(src/flow/persistence/project.h)
smartflow_public_header(src/workspace/ui/workflowWorkspaceWidget.h)

# Qt and the TypeScript package consume the same versioned workspace defaults.
set(view_defaults "${PROJECT_SOURCE_DIR}/src/flow/persistence/workspace-defaults.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${view_defaults}")
file(READ "${view_defaults}" view_json)
set(view_header "#pragma once\nnamespace smartflow::detail::project_view {\n")
foreach(key IN ITEMS minColumn maxColumn minRow maxRow minZoom maxZoom defaultColumn defaultRow defaultZoom
                     viewX viewY positionLimit viewportLimit gridX gridY columns spacingX spacingY
                     cardWidth headerHeight portRowHeight footerHeight rowStep cardGap rowClearance
                     fitPadding fitMaxZoom wheelZoom buttonZoom historyLimit)
  string(JSON value GET "${view_json}" "${key}")
  if(key MATCHES "(Column|Row|Zoom)$")
    set(view_type double)
  else()
    set(view_type int)
  endif()
  string(APPEND view_header "inline constexpr ${view_type} ${key}{${value}};\n")
endforeach()
foreach(index RANGE 0 3)
  string(JSON panel GET "${view_json}" panels ${index})
  string(APPEND view_header "inline constexpr const char* ${panel}Panel{\"${panel}\"};\n")
endforeach()
file(GENERATE OUTPUT "${smartflow_sdk_headers}/smartflow/detail/workspaceDefaults.h" CONTENT "${view_header}}\n")

# Flow needs only Qt Core, so headless hosts can use it alone.
add_library(Flow STATIC
  src/flow/component.cpp
  src/flow/componentDefinition.cpp
  src/flow/componentStorage.cpp
  src/flow/graphData.cpp
  src/flow/graphFlattening.cpp
  src/flow/graphView.cpp
  src/flow/internal.cpp
  src/flow/stepRegistration.cpp
  src/flow/stepRegistry.cpp
  src/flow/persistence/componentLibrary.cpp
  src/flow/persistence/jsonFile.cpp
  src/flow/persistence/workspaceData.cpp
  src/flow/persistence/project.cpp
  src/flow/validation.cpp
  src/flow/execution/executionPlan.cpp
  src/flow/execution/portableRun.cpp
  src/flow/execution/resultCache.cpp
  src/flow/execution/runPreviews.cpp
  src/flow/execution/runScheduler.cpp
  src/flow/execution/runSession.cpp
  src/flow/execution/runStatus.cpp
  src/flow/execution/runWorkers.cpp
  src/flow/execution/runner.cpp
  src/flow/execution/runnerReport.cpp
  src/flow/processOperation.cpp
  src/flow/pythonOperation.cpp)
add_library(SmartFlow::Flow ALIAS Flow)
target_include_directories(Flow PUBLIC
  $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
  $<BUILD_INTERFACE:${smartflow_sdk_headers}>
  $<INSTALL_INTERFACE:include>)
target_compile_features(Flow PUBLIC cxx_std_17)
target_link_libraries(Flow PUBLIC Qt6::Core)

# The workspace state compiles without Qt Widgets. The widget takes its object files instead of linking to it,
# because CMake would require a linked target in the exported SDK.
add_library(WorkspaceStateObjects OBJECT
  src/workspace/cardGeometry.cpp
  src/workspace/graphEdits.cpp
  src/workspace/workspaceState.h
  src/workspace/workspaceState.cpp
  src/workspace/workspaceEditing.cpp
  src/workspace/workspaceHistory.cpp
  src/workspace/workspaceLog.cpp
  src/workspace/workspaceComponentCommands.cpp
  src/workspace/workspaceFiles.cpp
  src/workspace/workspaceRecovery.cpp
  src/workspace/workspaceWorkflowLibrary.cpp
  src/workspace/workspaceExecution.cpp
  src/workspace/workspaceHelpers.cpp)
target_link_libraries(WorkspaceStateObjects PRIVATE Flow Qt6::Core Qt6::Concurrent)

add_library(WorkflowWorkspaceWidget STATIC
  $<TARGET_OBJECTS:WorkspaceStateObjects>
  $<TARGET_OBJECTS:AppLogModelObjects>
  $<TARGET_OBJECTS:AppLogPanelObjects>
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
  src/workspace/ui/workspaceLogWidget.cpp
  src/workspace/ui/workspaceToolbar.cpp
  src/workspace/ui/workspaceRunSettings.cpp
  src/workspace/ui/workspaceUi.cpp
  src/workspace/ui/workspaceComponentsMenu.cpp
  src/workspace/ui/workspaceUsePanel.cpp
  src/workspace/ui/workspaceViewerPanel.cpp
  src/workspace/ui/workspaceGanttPanel.cpp
  src/workspace/ui/workspaceInspectorPanel.cpp
  src/workspace/ui/canvasWidget.cpp)
add_library(SmartFlow::WorkflowWorkspaceWidget ALIAS WorkflowWorkspaceWidget)
target_link_libraries(WorkflowWorkspaceWidget
  PUBLIC Flow Qt6::Widgets
  PRIVATE Qt6::Concurrent)

# === Application: the desktop app and the command-line runner ===

add_library(Runtime STATIC src/runtime/runtime.cpp)
target_include_directories(Runtime PUBLIC src/runtime)
target_link_libraries(Runtime PUBLIC Flow)
if(WIN32)
  add_dependencies(Runtime python-runtime)
endif()

add_library(Demo STATIC
  src/app/demo/demo.cpp
  src/app/demo/imageDemo.cpp)
target_include_directories(Demo PUBLIC src/app/demo)
target_link_libraries(Demo
  PUBLIC Flow Qt6::Gui
  PRIVATE Runtime)

# The desktop app's startup, widgets, options and log, shared by smartflow-sandbox and the workspace test.
add_library(DesktopWidgets STATIC
  src/app/desktop/desktopApplication.cpp
  src/app/desktop/desktopLogging.cpp
  src/app/desktop/desktopOptions.cpp
  src/app/desktop/imageViewerWidget.cpp
  src/app/desktop/imagePreviewWidget.cpp)
target_include_directories(DesktopWidgets PUBLIC src/app/desktop)
target_compile_definitions(DesktopWidgets PRIVATE SMARTFLOW_VERSION="${PROJECT_VERSION}")
target_link_libraries(DesktopWidgets
  PUBLIC WorkflowWorkspaceWidget AppLog
  PRIVATE Demo Qt6::Concurrent)
if(SMARTFLOW_CRASH_REPORTS)
  target_compile_definitions(DesktopWidgets PUBLIC SMARTFLOW_CRASH_REPORTS)
  target_link_libraries(DesktopWidgets PUBLIC AppLogCrash)
endif()

qt_add_executable(smartflow-sandbox WIN32
  src/app/desktop/main.cpp
  src/app/demo/desktopDemo.cpp)
if(WIN32)
  target_sources(smartflow-sandbox PRIVATE resources/smartflow.rc)
  target_include_directories(smartflow-sandbox PRIVATE resources)
endif()
qt_add_resources(smartflow-sandbox app_icons
  PREFIX "/icons"
  BASE resources/icons
  FILES resources/icons/smartflow.png)
target_link_libraries(smartflow-sandbox PRIVATE DesktopWidgets Demo Runtime)
if(SMARTFLOW_CRASH_REPORTS)
  applog_deploy_crash_handler(smartflow-sandbox)
  if(MSVC)
    # A symbol file in Release too, to read crash dumps. The build folder keeps it and the install leaves it out.
    target_link_options(smartflow-sandbox PRIVATE $<$<CONFIG:Release>:/DEBUG> $<$<CONFIG:Release>:/OPT:REF>
      $<$<CONFIG:Release>:/OPT:ICF>)
  endif()
endif()

add_executable(smartflow-run
  src/app/runner/main.cpp
  src/app/runner/runnerRequest.cpp)
target_link_libraries(smartflow-run PRIVATE Demo Runtime)

# The build tree has the same python/ and examples/ folders as an install, so the programs run from both.
foreach(asset IN ITEMS
    python/smartflow/__init__.py
    python/smartflow/worker.py
    examples/component.project.json
    examples/image-contours.graph.json
    examples/number.graph.json
    examples/number.project.json
    examples/number.workspace.json
    examples/python_host.py
    examples/scale-twice.component.json
    examples/scale.py)
  configure_file("${asset}" "${PROJECT_BINARY_DIR}/${asset}" COPYONLY)
endforeach()

# === Tests ===

if(BUILD_TESTING)
  add_subdirectory(tests)
endif()

# === Install ===

# The SDK. tools/check_boundaries.py reads the exported targets from this file as text and accepts only these two.
install(TARGETS Flow EXPORT SmartFlowTargets ARCHIVE DESTINATION lib)
install(TARGETS WorkflowWorkspaceWidget EXPORT SmartFlowWidgetTargets ARCHIVE DESTINATION lib)
install(DIRECTORY include/ DESTINATION include FILES_MATCHING PATTERN "*.h")

# The CMake package. Flow and the widget have separate target files, so a Flow host does not need Qt Widgets.
set(package_dir lib/cmake/SmartFlow)
configure_package_config_file(cmake/SmartFlowConfig.cmake.in SmartFlowConfig.cmake
  INSTALL_DESTINATION ${package_dir})
# A host that asks for version 1.0 accepts any later 1.x. Raise the major version in project() when a change to the
# public headers breaks hosts.
write_basic_package_version_file("${PROJECT_BINARY_DIR}/SmartFlowConfigVersion.cmake"
  COMPATIBILITY SameMajorVersion)
install(FILES
  "${PROJECT_BINARY_DIR}/SmartFlowConfig.cmake"
  "${PROJECT_BINARY_DIR}/SmartFlowConfigVersion.cmake"
  DESTINATION ${package_dir})
install(EXPORT SmartFlowTargets NAMESPACE SmartFlow:: DESTINATION ${package_dir})
install(EXPORT SmartFlowWidgetTargets NAMESPACE SmartFlow:: DESTINATION ${package_dir})

# Keep the programs relative to the Python SDK and examples in every install.
install(TARGETS smartflow-sandbox smartflow-run RUNTIME DESTINATION bin)
if(SMARTFLOW_CRASH_REPORTS)
  install(PROGRAMS $<TARGET_FILE:crashpad_handler> DESTINATION bin)
  install(FILES "${applog_crash_notices}" DESTINATION docs/notices)
endif()
if(WIN32)
  set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION bin)
  include(InstallRequiredSystemLibraries)
  get_target_property(qmake Qt6::qmake IMPORTED_LOCATION)
  get_filename_component(qt_bin "${qmake}" DIRECTORY)
  find_program(WINDEPLOYQT_EXECUTABLE windeployqt HINTS "${qt_bin}" REQUIRED)
  # Deploy the matching Debug or Release Qt DLLs and leave the plugins beside the executable.
  install(CODE "
    execute_process(
      COMMAND \"${WINDEPLOYQT_EXECUTABLE}\"
        --no-translations --no-opengl-sw --no-system-d3d-compiler --no-compiler-runtime
        \"\${CMAKE_INSTALL_PREFIX}/bin/$<TARGET_FILE_NAME:smartflow-sandbox>\"
      COMMAND_ERROR_IS_FATAL ANY)
  ")
  install(DIRECTORY "${python_runtime_dir}/" DESTINATION libexec/python PATTERN ".stamp" EXCLUDE)
endif()

install(DIRECTORY python/ DESTINATION python PATTERN "__pycache__" EXCLUDE)

# Guides, examples and the checks for an installed copy. docs/agents and changes.md are records of the development work.
install(FILES README.md DESTINATION .)
install(DIRECTORY docs/ DESTINATION docs PATTERN "agents" EXCLUDE PATTERN "changes.md" EXCLUDE)
install(DIRECTORY examples/ DESTINATION examples PATTERN "__pycache__" EXCLUDE)
install(DIRECTORY tests/fixtures DESTINATION tests)
install(FILES tests/desktop.py tests/test_python_host.py DESTINATION tests)
