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

add_executable(workspace-state-test
  workspaceState.cpp
  $<TARGET_OBJECTS:WorkspaceStateObjects>)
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
set_tests_properties(core workspace-state workspace python-host PROPERTIES
  ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>"
  TIMEOUT 180)
