# The CTest suite. The test programs are built next to the application, so they find the same runtime files.
find_package(Qt6 6.5 REQUIRED COMPONENTS Test)

set(fixtures_dir "${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

add_executable(core-test
  core/main.cpp
  core/components.cpp
  core/graph.cpp
  core/planAndCache.cpp
  core/project.cpp
  core/registry.cpp
  core/scheduling.cpp)
target_link_libraries(core-test PRIVATE Flow)
target_compile_definitions(core-test PRIVATE FIXTURES="${fixtures_dir}")
add_test(NAME core COMMAND core-test)

add_executable(applog-test applog.cpp)
target_link_libraries(applog-test PRIVATE AppLog Qt6::Test)
add_test(NAME applog COMMAND applog-test -o -,txt)

add_executable(applog-panel-test applogPanel.cpp)
target_link_libraries(applog-panel-test PRIVATE AppLogPanel Qt6::Test)
add_test(NAME applog-panel COMMAND applog-panel-test -platform offscreen -o -,txt)

if(SMARTFLOW_CRASH_REPORTS)
  find_package(Qt6 6.5 REQUIRED COMPONENTS Network) # a local server that must receive nothing
  add_executable(applog-crash-test applogCrash.cpp)
  target_link_libraries(applog-crash-test PRIVATE AppLog AppLogCrash Qt6::Network Qt6::Test)
  applog_deploy_crash_handler(applog-crash-test)
  if(WIN32)
    # The test reads the function names in the dumps, so it needs a symbol file in Release too.
    target_link_libraries(applog-crash-test PRIVATE dbgeng)
    target_link_options(applog-crash-test PRIVATE /DEBUG /OPT:REF /OPT:ICF)
  endif()
  add_test(NAME applog-crash COMMAND applog-crash-test -o -,txt)
  set(crash_test applog-crash)
endif()

add_executable(workspace-state-test
  workspaceState.cpp
  $<TARGET_OBJECTS:WorkspaceStateObjects>
  $<TARGET_OBJECTS:AppLogModelObjects>)
target_link_libraries(workspace-state-test PRIVATE Flow Qt6::Concurrent Qt6::Test)
add_test(NAME workspace-state COMMAND workspace-state-test -o -,txt)

add_executable(workspace-test
  workspace/main.cpp
  workspace/support.cpp
  workspace/canvas.cpp
  workspace/components.cpp
  workspace/desktopWidgets.cpp
  workspace/documents.cpp
  workspace/hostLifetime.cpp
  workspace/inspector.cpp
  workspace/log.cpp
  workspace/recovery.cpp
  workspace/runs.cpp
  workspace/useMode.cpp)
target_link_libraries(workspace-test PRIVATE DesktopWidgets Demo Qt6::Test)
target_compile_definitions(workspace-test PRIVATE
  FIXTURES="${fixtures_dir}"
  PYTHON="${Python3_EXECUTABLE}")
if(SMARTFLOW_CRASH_REPORTS)
  applog_deploy_crash_handler(workspace-test)
endif()
add_test(NAME workspace COMMAND workspace-test -platform offscreen -o -,txt)

add_test(NAME python-host
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/test_python_host.py" "${PROJECT_BINARY_DIR}"
    --runner $<TARGET_FILE:smartflow-run>)

# These two read the sources and the root CMakeLists.txt as text.
add_test(NAME cpp-headers
  COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/check_cpp_headers.py")
add_test(NAME boundaries
  COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/check_boundaries.py" --qmake $<TARGET_FILE:Qt6::qmake>)

# The build tree has no Qt DLLs, so these find them in the Qt kit.
set_tests_properties(core applog applog-panel ${crash_test} workspace-state workspace python-host PROPERTIES
  ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>"
  TIMEOUT 180)
