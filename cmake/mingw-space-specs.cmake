# MinGW's built-in spec hands ld an unquoted absolute path for
# default-manifest.o. ld splits that path on spaces, so a toolchain installed
# under a username that contains spaces cannot link anything. Dropping that
# one entry leaves a normal Windows executable; the manifest only added DPI
# and common-controls metadata.
#
# This file runs before enable_language(), so the compiler ABI test links.

if(NOT CMAKE_HOST_WIN32)
  return()
endif()

set(_gta6_cc "${CMAKE_C_COMPILER}")
if(NOT _gta6_cc AND DEFINED ENV{CC} AND NOT "$ENV{CC}" STREQUAL "")
  set(_gta6_cc "$ENV{CC}")
endif()
if(NOT _gta6_cc)
  find_program(_gta6_cc NAMES gcc)
endif()
if(NOT _gta6_cc)
  return()
endif()

execute_process(
  COMMAND "${_gta6_cc}" -dumpspecs
  OUTPUT_VARIABLE _gta6_specs
  RESULT_VARIABLE _gta6_specs_rc
)
if(NOT _gta6_specs_rc EQUAL 0 OR NOT _gta6_specs MATCHES "default-manifest")
  return()
endif()

string(REPLACE "%{!shared:%:if-exists(default-manifest.o%s)}" "" _gta6_specs "${_gta6_specs}")

# gcc does not quote the -specs= argument, so the file has to live on a path
# with no spaces. The 8.3 short path of %TEMP% is that location on Windows.
execute_process(
  COMMAND powershell -NoProfile -Command "(New-Object -ComObject Scripting.FileSystemObject).GetFolder($env:TEMP).ShortPath"
  OUTPUT_VARIABLE _gta6_spec_dir
  OUTPUT_STRIP_TRAILING_WHITESPACE
)
string(REGEX REPLACE "[\r\n\"]" "" _gta6_spec_dir "${_gta6_spec_dir}")
if(NOT _gta6_spec_dir OR _gta6_spec_dir MATCHES "[ \t]")
  set(_gta6_spec_dir "${CMAKE_BINARY_DIR}")
endif()
string(REPLACE "\\" "/" _gta6_spec_dir "${_gta6_spec_dir}")
set(_gta6_spec_arg "${_gta6_spec_dir}/gta6-mingw-nospace.specs")
file(WRITE "${_gta6_spec_arg}" "${_gta6_specs}")
if(_gta6_spec_arg MATCHES "[ \t]")
  message(WARNING "MinGW specs path still contains spaces; linking may fail: ${_gta6_spec_arg}")
endif()

set(_gta6_spec_flag "-specs=${_gta6_spec_arg}")
message(STATUS "Using space-safe MinGW specs: ${_gta6_spec_flag}")
string(APPEND CMAKE_C_FLAGS_INIT " ${_gta6_spec_flag}")
string(APPEND CMAKE_CXX_FLAGS_INIT " ${_gta6_spec_flag}")
string(APPEND CMAKE_EXE_LINKER_FLAGS_INIT " ${_gta6_spec_flag}")
string(APPEND CMAKE_SHARED_LINKER_FLAGS_INIT " ${_gta6_spec_flag}")

# CMake's first compiler ABI check does not consistently honor the *_INIT
# variables from this top-level include. Put the same flag in the cache too,
# so both compiler probing and later targets can link under paths with spaces.
foreach(_gta6_flag_var CMAKE_C_FLAGS CMAKE_CXX_FLAGS CMAKE_EXE_LINKER_FLAGS CMAKE_SHARED_LINKER_FLAGS)
  if(NOT "${${_gta6_flag_var}}" MATCHES "-specs=")
    set(${_gta6_flag_var} "${${_gta6_flag_var}} ${_gta6_spec_flag}" CACHE STRING "" FORCE)
  endif()
endforeach()
