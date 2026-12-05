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
  POSITION_INDEPENDENT_CODE ON
  WINDOWS_EXPORT_ALL_SYMBOLS ON)
libflags_configure_target(libflags)
