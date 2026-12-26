# Stages the private Python runtime that ships with the application.
#
# The python-runtime target runs package_python.py with the interpreter that find_package(Python3) selected. The
# script copies that interpreter to libexec/python in the build tree and packs its precompiled standard library
# into a ZIP next to it. The root CMakeLists.txt installs python_runtime_dir.
#
# The runtime is staged again when the script, the interpreter file, or the interpreter's path or version changes.

set(python_runtime_dir "${PROJECT_BINARY_DIR}/libexec/python")
set(python_runtime_script "${PROJECT_SOURCE_DIR}/cmake/package_python.py")

# CMake rewrites this file only when its content changes, so selecting another interpreter restages the runtime and
# a plain reconfigure does not.
file(REAL_PATH "${Python3_EXECUTABLE}" python_runtime_interpreter)
string(SHA256 python_runtime_key "${python_runtime_interpreter}|${Python3_VERSION}")
set(python_runtime_key_file "${PROJECT_BINARY_DIR}/python-runtime.key")
file(GENERATE OUTPUT "${python_runtime_key_file}" CONTENT "${python_runtime_key}\n")

add_custom_command(
  OUTPUT "${python_runtime_dir}/.stamp"
  COMMAND "${Python3_EXECUTABLE}" -B "${python_runtime_script}" "${PROJECT_BINARY_DIR}" "${python_runtime_key}"
  DEPENDS "${python_runtime_script}" "${python_runtime_key_file}" "${Python3_EXECUTABLE}"
  COMMENT "Checking the private Python runtime"
  VERBATIM)
add_custom_target(python-runtime DEPENDS "${python_runtime_dir}/.stamp")
