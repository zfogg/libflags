set(LIBFLAGS_SOURCES
  options.c
  explicit.c
  format.c
  help.c
  json.c
  log.c
  commands.c
  levenshtein.c
  parsing/parsers.c
  builder/builder.c
  config/config.c
  config/json.c
  config/yaml.c
    config/keys.c
    storage.c
  completions/completions.c
  manpage/manpage.c
  manpage/formatter.c
  manpage/parser.c
)

add_library(libflags ${LIBFLAGS_SOURCES})
add_library(libflags::libflags ALIAS libflags)
set_target_properties(libflags PROPERTIES
  OUTPUT_NAME flags
  POSITION_INDEPENDENT_CODE ON)

cmake_utils_set_explicit_api(libflags)
get_target_property(_api_type libflags TYPE)
if(_api_type STREQUAL "SHARED_LIBRARY")
  target_compile_definitions(libflags PRIVATE FLAGS_BUILDING_DLL)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_options(libflags PRIVATE "LINKER:--exclude-libs,ALL")
  endif()
else()
  target_compile_definitions(libflags PUBLIC FLAGS_STATIC)
endif()

libflags_configure_target(libflags)
