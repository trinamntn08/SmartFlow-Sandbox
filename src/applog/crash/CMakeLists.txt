# Writes a crash dump from a separate program, crashpad_handler. An application that links AppLogCrash also calls
# applog_deploy_crash_handler(TARGET), installs the handler next to itself and installs applog_crash_notices.
#
# The configure step downloads this archive once. For a build without network access, unpack the archive and pass its
# folder with -DFETCHCONTENT_SOURCE_DIR_SENTRY_NATIVE=<folder>.
include(FetchContent)
if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW) # unpacked files get the current time
endif()
FetchContent_Declare(sentry_native
  URL https://github.com/getsentry/sentry-native/releases/download/0.17.8/sentry-native.zip
  URL_HASH SHA256=3040e052b657edbb69401b00b21b31d381d7fbfce33576bd22f3e32f58d89401
  SOURCE_SUBDIR only-unpack) # no such folder, so the archive is unpacked here and added below
FetchContent_MakeAvailable(sentry_native)

# No server, no upload code, and none of the project's own warnings, tests or Qt build steps.
set(SENTRY_BACKEND crashpad CACHE STRING "" FORCE)
set(SENTRY_TRANSPORT none CACHE STRING "" FORCE)
set(SENTRY_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(CMAKE_AUTOMOC OFF)
set(CMAKE_AUTOUIC OFF)
# Its programs stay in their own folder. crashpad_wer.dll must not end up beside the handler: the library would then
# add an entry to the user's registry at every start and never remove it.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/programs")
get_directory_property(project_options COMPILE_OPTIONS)
set_directory_properties(PROPERTIES COMPILE_OPTIONS "")
# EXCLUDE_FROM_ALL builds only what is used here and keeps the library's files out of the install.
add_subdirectory("${sentry_native_SOURCE_DIR}" "${sentry_native_BINARY_DIR}" EXCLUDE_FROM_ALL)
set_directory_properties(PROPERTIES COMPILE_OPTIONS "${project_options}")

add_library(AppLogCrash STATIC crashCapture.cpp)
target_include_directories(AppLogCrash PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/../..")
target_compile_features(AppLogCrash PUBLIC cxx_std_17)
target_link_libraries(AppLogCrash PUBLIC Qt6::Core PRIVATE sentry::sentry)

# Puts the handler next to a program in the build tree. The first program decides where the handler is built. Other
# programs in that folder need no copy, so a parallel build never writes the file twice at the same time.
function(applog_deploy_crash_handler target)
  add_dependencies(${target} crashpad_handler)
  get_property(is_placed GLOBAL PROPERTY applog_crash_handler_placed)
  if(NOT is_placed)
    get_target_property(folder ${target} RUNTIME_OUTPUT_DIRECTORY)
    if(NOT folder)
      get_target_property(folder ${target} BINARY_DIR)
    endif()
    set_target_properties(crashpad_handler PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${folder}")
    set_property(GLOBAL PROPERTY applog_crash_handler_placed TRUE)
  endif()
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
      $<TARGET_FILE:crashpad_handler> $<TARGET_FILE_DIR:${target}>
    VERBATIM)
endfunction()

# The licenses of the code that is compiled into the handler and AppLogCrash, in one file.
set(notices "${CMAKE_CURRENT_BINARY_DIR}/crash-handler-licenses.txt")
file(WRITE "${notices}" "crashpad_handler and the crash capture contain code from sentry-native 0.17.8 and its parts.\n")
foreach(part IN ITEMS
    "" external/crashpad/ external/crashpad/third_party/mini_chromium/mini_chromium/
    external/crashpad/third_party/zlib/zlib/ external/crashpad/third_party/mpack/
    external/crashpad/third_party/getopt/ external/crashpad/third_party/lss/lss/)
  file(READ "${sentry_native_SOURCE_DIR}/${part}LICENSE" license)
  file(APPEND "${notices}" "\n==== ${part}LICENSE ====\n\n${license}")
endforeach()
set(applog_crash_notices "${notices}" PARENT_SCOPE)
