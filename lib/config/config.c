#include <libflags/config.h>
#include "internal.h"
#include <libplatform/filesystem.h>
#include <libplatform/util/string.h>
#include <tomlc17.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const struct {
  const char *extension;
  flags_config_format_t format;
} config_extensions[] = {{".toml", FLAGS_CONFIG_TOML}, {".json", FLAGS_CONFIG_JSON}, {".yaml", FLAGS_CONFIG_YAML}, {".yml", FLAGS_CONFIG_YAML}};

static bool flags_config_extension_matches(const char *extension, const char *expected) {
  while (*expected) {
    char c = *extension++;
    if (c >= 'A' && c <= 'Z')
      c = (char)(c - 'A' + 'a');
    if (c != *expected++)
      return false;
  }
  return *extension == '\0';
}

flags_config_format_t flags_config_format_from_path(const char *path) {
  const char *extension = path ? strrchr(path, '.') : NULL;
  if (!extension)
    return FLAGS_CONFIG_AUTO;
  for (size_t i = 0; i < sizeof(config_extensions) / sizeof(*config_extensions); ++i)
    if (flags_config_extension_matches(extension, config_extensions[i].extension))
      return config_extensions[i].format;
  return FLAGS_CONFIG_AUTO;
}

flags_config_format_t flags_config_format_from_name(const char *name) {
  if (name)
    for (size_t i = 0; i < sizeof(config_extensions) / sizeof(*config_extensions); ++i)
      if (flags_config_extension_matches(name, config_extensions[i].extension + 1))
        return config_extensions[i].format;
  return FLAGS_CONFIG_AUTO;
}

static bool flags_config_valid_basename(const char *basename) {
  return basename && *basename && !strpbrk(basename, "/\\");
}

static bool flags_config_join_path(const char *directory, const char *filename, char *path, size_t size) {
  size_t length = strlen(directory);
  const char *separator = length && directory[length - 1] != '/' && directory[length - 1] != '\\' ? "/" : "";
  int written = snprintf(path, size, "%s%s%s", directory, separator, filename);
  return written >= 0 && (size_t)written < size;
}

static bool flags_config_add_user_file(config_file_list_t *files, const char *path) {
  if (!platform_is_regular_file(path))
    return true;
  for (size_t i = 0; i < files->count; ++i)
    if (strcmp(files->files[i].path, path) == 0)
      return true;

  char *copy = platform_strdup(path);
  if (!copy)
    return false;
  if (files->count == files->capacity) {
    config_file_result_t *grown = realloc(files->files, (files->count + 1) * sizeof(*files->files));
    if (!grown) {
      free(copy);
      return false;
    }
    files->files = grown;
    ++files->capacity;
  }
  if (files->count)
    memmove(files->files + 1, files->files, files->count * sizeof(*files->files));
  files->files[0] = (config_file_result_t){.path = copy, .exists = true};
  ++files->count;
  for (size_t i = 1; i < files->count && i <= UINT8_MAX; ++i)
    files->files[i].priority = (uint8_t)i;
  return true;
}

flags_config_search_result_t flags_config_discover(const char *basename, config_file_list_t *files, const char **extension) {
  if (extension)
    *extension = NULL;
  if (!files)
    return FLAGS_CONFIG_SEARCH_ERROR;
  *files = (config_file_list_t){0};
  if (!flags_config_valid_basename(basename))
    return FLAGS_CONFIG_SEARCH_ERROR;

  char *directory = platform_get_config_dir(NULL);
  const char *found_extension = NULL;
  flags_config_search_result_t result = FLAGS_CONFIG_SEARCH_OK;
  for (size_t i = 0; i < sizeof(config_extensions) / sizeof(*config_extensions); ++i) {
    char filename[PLATFORM_MAX_PATH_LENGTH];
    char user_path[PLATFORM_MAX_PATH_LENGTH];
    const char *suffix = config_extensions[i].extension;
    int length = snprintf(filename, sizeof(filename), "%s%s", basename, suffix);
    config_file_list_t matches = {0};
    if (length < 0 || (size_t)length >= sizeof(filename) || platform_find_config_file(filename, &matches) != 0 ||
        (directory && (!flags_config_join_path(directory, filename, user_path, sizeof(user_path)) || !flags_config_add_user_file(&matches, user_path)))) {
      result = FLAGS_CONFIG_SEARCH_ERROR;
    } else if (matches.count) {
      if (found_extension) {
        result = FLAGS_CONFIG_SEARCH_CONFLICT;
      } else {
        *files = matches;
        matches = (config_file_list_t){0};
        found_extension = suffix;
      }
    }
    config_file_list_destroy(&matches);
    if (result != FLAGS_CONFIG_SEARCH_OK)
      break;
  }
  free(directory);
  if (result != FLAGS_CONFIG_SEARCH_OK) {
    config_file_list_destroy(files);
    *files = (config_file_list_t){0};
  } else if (extension) {
    *extension = found_extension;
  }
  return result;
}

static bool flags_config_load_toml_scoped(flags_context_t *context, const char *path, const char *scope);

bool flags_config_load(flags_context_t *context, const char *path, flags_config_format_t format) {
  return flags_config_load_scoped(context, path, format, NULL);
}

bool flags_config_load_scoped(flags_context_t *context, const char *path, flags_config_format_t format,
                              const char *scope) {
  if (format == FLAGS_CONFIG_AUTO)
    format = flags_config_format_from_path(path);
  switch (format) {
  case FLAGS_CONFIG_TOML:
    return flags_config_load_toml_scoped(context, path, scope);
  case FLAGS_CONFIG_JSON:
    return flags_config_load_json_scoped(context, path, scope);
  case FLAGS_CONFIG_YAML:
    return flags_config_load_yaml_scoped(context, path, scope);
  default:
    return false;
  }
}

bool flags_config_write(const flags_context_t *context, const char *path, flags_config_format_t format) {
  if (format == FLAGS_CONFIG_AUTO)
    format = flags_config_format_from_path(path);
  switch (format) {
  case FLAGS_CONFIG_TOML:
    return flags_config_write_toml(context, path);
  case FLAGS_CONFIG_JSON:
    return flags_config_write_json(context, path);
  case FLAGS_CONFIG_YAML:
    return flags_config_write_yaml(context, path);
  default:
    return false;
  }
}

bool flags_config_set_text(flags_context_t *context, const flags_option_spec_t *option, const char *text) {
  // A file parser owns the text. Store an independent value, or let an
  // application parser or callback consume it while it is still available.
  switch (option->type) {
  case FLAGS_TYPE_STRING:
  case FLAGS_TYPE_BOOL:
  case FLAGS_TYPE_INT64:
  case FLAGS_TYPE_UINT64:
  case FLAGS_TYPE_PORT:
  case FLAGS_TYPE_DURATION:
  case FLAGS_TYPE_SIZE:
  case FLAGS_TYPE_RATE:
  case FLAGS_TYPE_DOUBLE:
  case FLAGS_TYPE_PERCENT:
  case FLAGS_TYPE_DECIBEL:
  case FLAGS_TYPE_ENUM:
    break;
  default:
    if (!option->parse && option->storage_size != 0)
      return false;
    break;
  }
  return flags_set_text(context, option->name, text, FLAGS_SOURCE_CONFIG);
}

bool flags_config_write_bytes(const char *path, const char *data, size_t size) {
  FILE *output = strcmp(path, "-") == 0 ? stdout : platform_fopen("libflags_config", path, "wb");
  if (!output)
    return false;
  bool written = fwrite(data, 1, size, output) == size;
  return (output == stdout ? fflush(output) : fclose(output)) == 0 && written;
}

static bool flags_config_write_string(FILE *output, const char *name, const char *value) {
  if (fprintf(output, "%s = \"", name) < 0)
    return false;
  for (const unsigned char *cursor = (const unsigned char *)(value ? value : ""); *cursor; ++cursor) {
    switch (*cursor) {
    case '\\':
      if (fputs("\\\\", output) == EOF)
        return false;
      break;
    case '"':
      if (fputs("\\\"", output) == EOF)
        return false;
      break;
    case '\n':
      if (fputs("\\n", output) == EOF)
        return false;
      break;
    case '\r':
      if (fputs("\\r", output) == EOF)
        return false;
      break;
    case '\t':
      if (fputs("\\t", output) == EOF)
        return false;
      break;
    default:
      if (fputc(*cursor, output) == EOF)
        return false;
      break;
    }
  }
  return fputs("\"\n", output) != EOF;
}

static bool flags_config_apply_datum(flags_context_t *context, const flags_option_spec_t *option, toml_datum_t datum) {
  if (option->type == FLAGS_TYPE_CUSTOM) {
    char text[128];
    switch (datum.type) {
    case TOML_STRING:
      return flags_was_explicitly_set(context, option->name) || flags_set_text(context, option->name, datum.u.s, FLAGS_SOURCE_CONFIG);
    case TOML_INT64:
      snprintf(text, sizeof(text), "%lld", (long long)datum.u.int64);
      break;
    case TOML_FP64:
      snprintf(text, sizeof(text), "%.17g", datum.u.fp64);
      break;
    case TOML_BOOLEAN:
      snprintf(text, sizeof(text), "%s", datum.u.boolean ? "true" : "false");
      break;
    default:
      return false;
    }
    return flags_was_explicitly_set(context, option->name) || flags_set_text(context, option->name, text, FLAGS_SOURCE_CONFIG);
  }
  flags_value_t value = {0};
  switch (datum.type) {
  case TOML_STRING:
    /* TOML users commonly quote values that are numeric or boolean in the
     * hand-written configuration.  Reuse the normal text parser so config,
     * environment, and command-line sources accept the same value syntax. */
    if (option->type != FLAGS_TYPE_STRING)
      return flags_was_explicitly_set(context, option->name) || flags_set_text(context, option->name, datum.u.s, FLAGS_SOURCE_CONFIG);
    value.string = datum.u.s;
    break;
  case TOML_INT64:
    if (option->type != FLAGS_TYPE_INT64 && option->type != FLAGS_TYPE_UINT64 && option->type != FLAGS_TYPE_PORT)
      return false;
    value.integer = datum.u.int64;
    break;
  case TOML_FP64:
    if (option->type != FLAGS_TYPE_DOUBLE && option->type != FLAGS_TYPE_PERCENT && option->type != FLAGS_TYPE_DECIBEL)
      return false;
    value.number = datum.u.fp64;
    break;
  case TOML_BOOLEAN:
    if (option->type != FLAGS_TYPE_BOOL)
      return false;
    value.boolean = datum.u.boolean;
    break;
  default:
    return false;
  }
  if (flags_was_explicitly_set(context, option->name))
    return true;
  return flags_set(context, option->name, &value, FLAGS_SOURCE_CONFIG);
}

bool flags_config_load_toml(flags_context_t *context, const char *path) {
  return flags_config_load_toml_scoped(context, path, NULL);
}

static bool flags_config_load_toml_scoped(flags_context_t *context, const char *path, const char *scope) {
  if (!context || !path)
    return false;
  FILE *input = strcmp(path, "-") == 0 ? stdin : platform_fopen("libflags_config", path, "rb");
  if (!input)
    return false;
  toml_result_t result = toml_parse_file(input);
  if (input != stdin)
    fclose(input);
  if (!result.ok)
    return false;
  bool success = true;
  toml_datum_t section = scope ? toml_get(result.toptab, scope) : (toml_datum_t){0};
  const flags_schema_t *schema = flags_context_schema(context);
  for (size_t i = 0; i < schema->option_count; ++i) {
    const flags_option_spec_t *option = &schema->options[i];
    const char *key = option->config_key ? option->config_key : option->name;
    toml_datum_t datum = toml_seek(section, key);
    if (datum.type == TOML_UNKNOWN)
      datum = toml_seek(result.toptab, key);
    if (datum.type != TOML_UNKNOWN && !flags_config_apply_datum(context, option, datum)) {
      success = false;
      break;
    }
  }
  toml_free(result);
  return success;
}

bool flags_config_write_toml(const flags_context_t *context, const char *path) {
  if (!context || !path)
    return false;
  FILE *output = strcmp(path, "-") == 0 ? stdout : platform_fopen("libflags_config", path, "wb");
  if (!output)
    return false;
  bool success = true;
  char current_group[256] = {0};
  const flags_schema_t *schema = flags_context_schema(context);
  for (size_t i = 0; i < schema->option_count; ++i) {
    const flags_option_spec_t *option = &schema->options[i];
    flags_value_t value = {0};
    if (!flags_get(context, option->name, &value)) {
      success = false;
      break;
    }
    const char *key = option->config_key ? option->config_key : option->name;
    const char *field = key;
    if (option->config_key) {
      const char *separator = strchr(key, '.');
      if (separator) {
        size_t group_length = (size_t)(separator - key);
        if (group_length >= sizeof(current_group)) {
          success = false;
          break;
        }
        if (strncmp(current_group, key, group_length) != 0 || current_group[group_length] != '\0') {
          memcpy(current_group, key, group_length);
          current_group[group_length] = '\0';
          if (fprintf(output, "\n[%s]\n", current_group) < 0) {
            success = false;
            break;
          }
        }
        field = separator + 1;
      }
    }
    switch (option->type) {
    case FLAGS_TYPE_BOOL:
      fprintf(output, "%s = %s\n", field, value.boolean ? "true" : "false");
      break;
    case FLAGS_TYPE_INT64:
    case FLAGS_TYPE_PORT:
      fprintf(output, "%s = %lld\n", field, (long long)value.integer);
      break;
    case FLAGS_TYPE_UINT64:
    case FLAGS_TYPE_DURATION:
    case FLAGS_TYPE_SIZE:
    case FLAGS_TYPE_RATE:
      fprintf(output, "%s = %llu\n", field, (unsigned long long)value.unsigned_integer);
      break;
    case FLAGS_TYPE_DOUBLE:
    case FLAGS_TYPE_PERCENT:
    case FLAGS_TYPE_DECIBEL: {
      char number[64];
      int length = snprintf(number, sizeof(number), "%.17g", value.number);
      if (length < 0 || (size_t)length >= sizeof(number) || fprintf(output, "%s = %s%s\n", field, number, strspn(number, "-0123456789") == (size_t)length ? ".0" : "") < 0)
        success = false;
      break;
    }
    default:
      if (!flags_config_write_string(output, field, value.string))
        success = false;
      break;
    }
  }
  return (output == stdout ? fflush(output) : fclose(output)) == 0 && success;
}
