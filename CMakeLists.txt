cmake_minimum_required(VERSION 3.20)
cmake_policy(SET CMP0131 NEW)
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
  include("${CMAKE_CURRENT_SOURCE_DIR}/deps/cmake-utils/build_system/Multiple.cmake")
  cmake_utils_select_build_system()
endif()

project(libflags VERSION 0.4.0 LANGUAGES C CXX)
include(${CMAKE_CURRENT_SOURCE_DIR}/deps/cmake-utils/CacheLauncher.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/deps/cmake-utils/CxxApi.cmake)
cmake_utils_configure_cache_launcher()
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
set(LIBFLAGS_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")

# Embedders may provide a shared dependency source cache. Standalone libflags
# keeps generated/fetched dependency state in its own build tree instead of
# assuming an embedding project's cache layout.
if(NOT DEFINED LIBFLAGS_DEPS_CACHE_ROOT)
  if(DEFINED DEPENDENCY_CACHE_ROOT AND NOT DEPENDENCY_CACHE_ROOT STREQUAL "")
    set(LIBFLAGS_DEPS_CACHE_ROOT "${DEPENDENCY_CACHE_ROOT}")
  else()
    set(LIBFLAGS_DEPS_CACHE_ROOT "${CMAKE_BINARY_DIR}/.deps-cache")
  endif()
endif()
set(LIBFLAGS_DEPS_CACHE_ROOT "${LIBFLAGS_DEPS_CACHE_ROOT}" CACHE PATH
    "Dependency source cache used when libflags is built standalone")
include(FetchContent)
set(FETCHCONTENT_BASE_DIR "${LIBFLAGS_DEPS_CACHE_ROOT}" CACHE PATH
    "FetchContent cache used by libflags dependencies" FORCE)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/LibflagsDependencies.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/LibflagsTarget.cmake)
set(LIBFLAGS_LIBPLATFORM_SOURCE_DIR "${LIBFLAGS_SOURCE_DIR}/deps/libplatform" CACHE PATH
    "Existing libplatform source tree")
set(LIBFLAGS_PCRE2_INCLUDE_DIRS "" CACHE STRING "PCRE2 include directories supplied by the embedding project")
set(LIBFLAGS_PCRE2_LIBRARIES "" CACHE STRING "PCRE2 libraries or targets supplied by the embedding project")
set(LIBFLAGS_YYJSON_INCLUDE_DIRS "" CACHE STRING "yyjson include directories supplied by the embedding project")
set(LIBFLAGS_YYJSON_LIBRARIES "" CACHE STRING "yyjson libraries or targets supplied by the embedding project")
set(LIBFLAGS_CYAML_SOURCE_DIR "${LIBFLAGS_SOURCE_DIR}/deps/cyaml" CACHE PATH "Existing cyaml source tree")
set(LIBFLAGS_UTF8PROC_SOURCE_DIR "${LIBFLAGS_SOURCE_DIR}/deps/utf8proc" CACHE PATH
    "Existing utf8proc source tree")
set(LIBFLAGS_UTF8PROC_TARGET "" CACHE STRING
    "utf8proc target supplied by the embedding project")
option(LIBFLAGS_BUILD_TESTS "Build libflags tests" OFF)
set(LIBFLAGS_CATCH2_SOURCE_DIR "" CACHE PATH "Existing Catch2 v3 source tree")
set(LIBFLAGS_CATCH2_TAG "v3.16.1" CACHE STRING "Catch2 v3 tag used for libflags tests")
set(_libflags_library_type)
if(NOT BUILD_SHARED_LIBS)
  set(_libflags_library_type STATIC)
endif()
if(LIBFLAGS_BUILD_TESTS)
  enable_testing()
  if(LIBFLAGS_CATCH2_SOURCE_DIR AND EXISTS "${LIBFLAGS_CATCH2_SOURCE_DIR}/CMakeLists.txt")
    add_subdirectory("${LIBFLAGS_CATCH2_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/catch2" EXCLUDE_FROM_ALL)
  else()
    add_subdirectory("${LIBFLAGS_SOURCE_DIR}/deps/catch2" "${CMAKE_CURRENT_BINARY_DIR}/catch2" EXCLUDE_FROM_ALL)
  endif()
endif()
if(NOT TARGET libplatform::libplatform AND NOT TARGET libplatform AND NOT TARGET libplatform-objects)
  # Embedders may add libplatform before libflags. Reuse that target instead of
  # fetching a second copy into the dependency cache.
  if(TARGET libplatform)
    add_library(libplatform::libplatform ALIAS libplatform)
  endif()
endif()
if(NOT TARGET libplatform::libplatform AND NOT TARGET libplatform AND NOT TARGET libplatform-objects)
  set(LIBPLATFORM_UTF8PROC_SOURCE_DIR "${LIBFLAGS_UTF8PROC_SOURCE_DIR}" CACHE PATH
      "utf8proc source directory for libplatform")
  if(LIBFLAGS_UTF8PROC_TARGET AND NOT LIBPLATFORM_UTF8PROC_TARGET)
    set(LIBPLATFORM_UTF8PROC_TARGET "${LIBFLAGS_UTF8PROC_TARGET}" CACHE STRING
        "Existing CMake target providing utf8proc" FORCE)
  endif()
  if(LIBFLAGS_LIBPLATFORM_SOURCE_DIR AND EXISTS "${LIBFLAGS_LIBPLATFORM_SOURCE_DIR}/CMakeLists.txt")
    set(LIBPLATFORM_BUILD_TESTS OFF CACHE BOOL "Disable libplatform standalone tests" FORCE)
    add_subdirectory("${LIBFLAGS_LIBPLATFORM_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/libplatform")
  else()
    set(LIBPLATFORM_BUILD_TESTS OFF CACHE BOOL "Disable libplatform standalone tests" FORCE)
    FetchContent_Declare(libplatform
      GIT_REPOSITORY https://github.com/zfogg/libplatform.git
      GIT_TAG 755134ae1116e450be037e8eaf2cd746add23c8c
      SOURCE_DIR "${LIBFLAGS_DEPS_CACHE_ROOT}/libplatform-src")
    FetchContent_MakeAvailable(libplatform)
  endif()
endif()
set(LIBFLAGS_TOMLC17_SOURCE_DIR "${LIBFLAGS_SOURCE_DIR}/deps/tomlc17" CACHE PATH "Existing tomlc17 source tree")
if(LIBFLAGS_TOMLC17_SOURCE_DIR AND EXISTS "${LIBFLAGS_TOMLC17_SOURCE_DIR}/src/tomlc17.c")
  add_library(libflags-tomlc17 ${_libflags_library_type} "${LIBFLAGS_TOMLC17_SOURCE_DIR}/src/tomlc17.c")
  target_include_directories(libflags-tomlc17 PUBLIC
    $<BUILD_INTERFACE:${LIBFLAGS_TOMLC17_SOURCE_DIR}/src>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/tomlc17>)
else()
  FetchContent_Declare(tomlc17
    GIT_REPOSITORY https://github.com/cktan/tomlc17.git
    GIT_TAG main
    SOURCE_DIR "${LIBFLAGS_DEPS_CACHE_ROOT}/tomlc17-src")
  FetchContent_MakeAvailable(tomlc17)
  if(NOT TARGET libflags-tomlc17)
    add_library(libflags-tomlc17 ${_libflags_library_type} "${tomlc17_SOURCE_DIR}/src/tomlc17.c")
    target_include_directories(libflags-tomlc17 PUBLIC
      $<BUILD_INTERFACE:${tomlc17_SOURCE_DIR}/src>
      $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/tomlc17>)
  endif()
endif()
unset(_libflags_library_type)

set_target_properties(libflags-tomlc17 PROPERTIES
  POSITION_INDEPENDENT_CODE ON
  WINDOWS_EXPORT_ALL_SYMBOLS ON)
libflags_configure_pcre2()
libflags_configure_yyjson()
libflags_configure_cyaml()
if(NOT LIBFLAGS_UTF8PROC_TARGET)
  if(TARGET utf8proc::utf8proc)
    set(LIBFLAGS_UTF8PROC_TARGET utf8proc::utf8proc)
  elseif(TARGET utf8proc)
    set(LIBFLAGS_UTF8PROC_TARGET utf8proc)
  elseif(LIBFLAGS_UTF8PROC_SOURCE_DIR AND EXISTS "${LIBFLAGS_UTF8PROC_SOURCE_DIR}/CMakeLists.txt")
    if(NOT TARGET utf8proc)
      add_subdirectory("${LIBFLAGS_UTF8PROC_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/utf8proc" EXCLUDE_FROM_ALL)
    endif()
    if(TARGET utf8proc::utf8proc)
      set(LIBFLAGS_UTF8PROC_TARGET utf8proc::utf8proc)
    else()
      set(LIBFLAGS_UTF8PROC_TARGET utf8proc)
    endif()
  endif()
endif()
add_subdirectory(lib)
if(PROJECT_IS_TOP_LEVEL AND NOT EMSCRIPTEN)
  target_compile_definitions(libflags PRIVATE "$<$<CONFIG:Debug>:DEBUG_MEMORY>")
  if(TARGET libplatform-objects)
    target_compile_definitions(libplatform-objects PRIVATE "$<$<CONFIG:Debug>:DEBUG_MEMORY>")
  endif()
endif()
add_subdirectory(tests)
if(PROJECT_IS_TOP_LEVEL)
  set(_libflags_export_args EXPORT libflagsTargets)
else()
  set(_libflags_export_args)
endif()
if(PROJECT_IS_TOP_LEVEL)
install(TARGETS libflags ${_libflags_export_args}
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
else()
install(TARGETS libflags
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
if(TARGET libplatform)
  install(TARGETS libplatform ${_libflags_export_args}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
if(TARGET libplatform-utf8proc)
  install(TARGETS libplatform-utf8proc ${_libflags_export_args}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
if(TARGET libflags-tomlc17)
  install(TARGETS libflags-tomlc17 ${_libflags_export_args}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
foreach(_libflags_dependency_target IN ITEMS utf8proc pcre2-8-static yyjson)
  if(TARGET "${_libflags_dependency_target}")
    install(TARGETS "${_libflags_dependency_target}" ${_libflags_export_args}
      ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
      LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
      RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  endif()
endforeach()
unset(_libflags_dependency_target)
if(PROJECT_IS_TOP_LEVEL)
  install(TARGETS cyaml_static ${_libflags_export_args}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    PUBLIC_HEADER DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
endif()
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
if(EXISTS "${LIBFLAGS_LIBPLATFORM_SOURCE_DIR}/include")
  install(DIRECTORY "${LIBFLAGS_LIBPLATFORM_SOURCE_DIR}/include/"
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
endif()
if(EXISTS "${LIBFLAGS_TOMLC17_SOURCE_DIR}/src/tomlc17.h")
  install(FILES "${LIBFLAGS_TOMLC17_SOURCE_DIR}/src/tomlc17.h"
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/tomlc17")
endif()
if(PROJECT_IS_TOP_LEVEL)
install(EXPORT libflagsTargets NAMESPACE libflags::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/libflags)
configure_package_config_file(
  "${CMAKE_CURRENT_SOURCE_DIR}/cmake/libflagsConfig.cmake.in"
  "${CMAKE_CURRENT_BINARY_DIR}/libflagsConfig.cmake"
  INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/libflags")
write_basic_package_version_file(
  "${CMAKE_CURRENT_BINARY_DIR}/libflagsConfigVersion.cmake"
  COMPATIBILITY SameMajorVersion)
install(FILES
  "${CMAKE_CURRENT_BINARY_DIR}/libflagsConfig.cmake"
  "${CMAKE_CURRENT_BINARY_DIR}/libflagsConfigVersion.cmake"
  DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/libflags")
install(FILES LICENSE DESTINATION "${CMAKE_INSTALL_DATADIR}/libflags")
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/pkgconfig/libflags.pc.in"
  "${CMAKE_CURRENT_BINARY_DIR}/libflags.pc" @ONLY)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/libflags.pc"
  DESTINATION "${CMAKE_INSTALL_LIBDIR}/pkgconfig")
endif()

include(${CMAKE_CURRENT_SOURCE_DIR}/deps/cmake-utils/build_system/LinkerSummary.cmake)
cmake_utils_log_toolchain_summary()

