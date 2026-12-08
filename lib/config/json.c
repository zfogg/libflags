#include <libflags/config.h>
#include "internal.h"
#include <libplatform/filesystem.h>
#include <yyjson.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static yyjson_val *flags_config_find_json_value(yyjson_val *object, const char *key) {
  const char *separator;
  while ((separator = strchr(key, '.')) != NULL) {
    object = yyjson_obj_getn(object, key, (size_t)(separator - key));
    if (!yyjson_is_obj(object))
      return NULL;
    key = separator + 1;
  }
  return yyjson_obj_get(object, key);
}

static bool flags_config_apply_json_value(flags_context_t *context, const flags_option_spec_t *option, yyjson_val *input) {
  if (yyjson_is_str(input)) {
    const char *text = yyjson_get_str(input);
    return strlen(text) == yyjson_get_len(input) && flags_config_set_text(context, option, text);
  }

  if (option->type == FLAGS_TYPE_CUSTOM) {
    if ((option->storage_size != 0 && !option->parse) || (!yyjson_is_num(input) && !yyjson_is_bool(input)))
      return false;
    char *text = yyjson_val_write(input, 0, NULL);
    bool success = text && flags_set_text(context, option->name, text, FLAGS_SOURCE_CONFIG);
    free(text);
    return success;
  }

  flags_value_t value = {0};
  switch (option->type) {
  case FLAGS_TYPE_BOOL:
    if (!yyjson_is_bool(input))
      return false;
    value.boolean = yyjson_get_bool(input);
    break;
  case FLAGS_TYPE_INT64:
    if (yyjson_is_sint(input))
      value.integer = yyjson_get_sint(input);
    else if (yyjson_is_uint(input) && yyjson_get_uint(input) <= INT64_MAX)
      value.integer = (int64_t)yyjson_get_uint(input);
    else
      return false;
    break;
  case FLAGS_TYPE_PORT:
    if (!yyjson_is_uint(input) || yyjson_get_uint(input) > UINT16_MAX)
      return false;
    value.integer = (int64_t)yyjson_get_uint(input);
    break;
  case FLAGS_TYPE_UINT64:
  case FLAGS_TYPE_DURATION:
  case FLAGS_TYPE_SIZE:
  case FLAGS_TYPE_RATE:
    if (!yyjson_is_uint(input))
      return false;
    value.unsigned_integer = yyjson_get_uint(input);
    break;
  case FLAGS_TYPE_DOUBLE:
  case FLAGS_TYPE_PERCENT:
  case FLAGS_TYPE_DECIBEL:
    if (!yyjson_is_num(input))
      return false;
    value.number = yyjson_get_num(input);
    break;
  default:
    return false;
  }
  return flags_set(context, option->name, &value, FLAGS_SOURCE_CONFIG);
}

bool flags_config_load_json(flags_context_t *context, const char *path) {
  return flags_config_load_json_scoped(context, path, NULL);
}

bool flags_config_load_json_scoped(flags_context_t *context, const char *path, const char *scope) {
  if (!context || !path)
    return false;

  FILE *input = strcmp(path, "-") == 0 ? stdin : platform_fopen("libflags_config", path, "rb");
  if (!input)
    return false;
  yyjson_doc *document = yyjson_read_fp(input, 0, NULL, NULL);
  if (input != stdin)
    fclose(input);
  if (!document)
    return false;

  yyjson_val *root = yyjson_doc_get_root(document);
  bool success = yyjson_is_obj(root);
  yyjson_val *section = scope ? yyjson_obj_get(root, scope) : NULL;
  const flags_schema_t *schema = flags_context_schema(context);
  for (size_t i = 0; success && i < schema->option_count; ++i) {
    const flags_option_spec_t *option = &schema->options[i];
    if (flags_was_explicitly_set(context, option->name))
      continue;
    const char *key = option->config_key ? option->config_key : option->name;
    yyjson_val *value = flags_config_find_json_value(section, key);
    if (!value)
      value = flags_config_find_json_value(root, key);
    if (value)
      success = flags_config_apply_json_value(context, option, value);
  }
  yyjson_doc_free(document);
  return success;
}

static bool flags_config_add_json_value(yyjson_mut_doc *document, yyjson_mut_val *object, const char *key, yyjson_mut_val *value) {
  if (!value)
    return false;

  const char *separator;
  while ((separator = strchr(key, '.')) != NULL) {
    size_t length = (size_t)(separator - key);
    yyjson_mut_val *group = yyjson_mut_obj_getn(object, key, length);
    if (!group) {
      group = yyjson_mut_obj(document);
      if (!yyjson_mut_obj_add(object, yyjson_mut_strn(document, key, length), group))
        return false;
    } else if (!yyjson_mut_is_obj(group)) {
      return false;
    }
    object = group;
    key = separator + 1;
  }
  return !yyjson_mut_obj_get(object, key) && yyjson_mut_obj_add_val(document, object, key, value);
}

static bool flags_config_write_json_option(const flags_context_t *context, const flags_option_spec_t *option, yyjson_mut_doc *document, yyjson_mut_val *root) {
  if (option->storage_size == 0)
    return true;
  flags_value_t value;
  if (!flags_get(context, option->name, &value))
    return false;

  yyjson_mut_val *entry;
  switch (option->type) {
  case FLAGS_TYPE_BOOL:
    entry = yyjson_mut_bool(document, value.boolean);
    break;
  case FLAGS_TYPE_INT64:
  case FLAGS_TYPE_PORT:
    entry = yyjson_mut_sint(document, value.integer);
    break;
  case FLAGS_TYPE_UINT64:
  case FLAGS_TYPE_DURATION:
  case FLAGS_TYPE_SIZE:
  case FLAGS_TYPE_RATE:
    entry = yyjson_mut_uint(document, value.unsigned_integer);
    break;
  case FLAGS_TYPE_DOUBLE:
    entry = yyjson_mut_real(document, value.number);
    break;
  case FLAGS_TYPE_PERCENT:
    entry = value.percent.automatic ? yyjson_mut_str(document, "auto") : yyjson_mut_real(document, value.percent.value);
    break;
  case FLAGS_TYPE_DECIBEL:
    entry = value.decibel.automatic ? yyjson_mut_str(document, "auto") : yyjson_mut_real(document, value.decibel.value);
    break;
  case FLAGS_TYPE_ENUM:
    if (!option->enum_values || value.unsigned_integer >= option->enum_value_count)
      return false;
    entry = yyjson_mut_str(document, option->enum_values[value.unsigned_integer]);
    break;
  case FLAGS_TYPE_STRING:
    if (!value.string)
      return true;
    entry = yyjson_mut_strcpy(document, value.string);
    break;
  default:
    return true;
  }
  return flags_config_add_json_value(document, root, option->config_key ? option->config_key : option->name, entry);
}

char *flags_config_serialize_json(const flags_context_t *context, size_t *size) {
  yyjson_mut_doc *document = yyjson_mut_doc_new(NULL);
  if (!document)
    return NULL;

  yyjson_mut_val *root = yyjson_mut_obj(document);
  yyjson_mut_doc_set_root(document, root);
  bool success = root != NULL;
  const flags_schema_t *schema = flags_context_schema(context);
  for (size_t i = 0; success && i < schema->option_count; ++i)
    success = flags_config_write_json_option(context, &schema->options[i], document, root);

  char *json = success ? yyjson_mut_write(document, YYJSON_WRITE_PRETTY | YYJSON_WRITE_NEWLINE_AT_END, size) : NULL;
  yyjson_mut_doc_free(document);
  return json;
}

bool flags_config_write_json(const flags_context_t *context, const char *path) {
  if (!context || !path)
    return false;
  size_t size = 0;
  char *json = flags_config_serialize_json(context, &size);
  bool success = json && flags_config_write_bytes(path, json, size);
  free(json);
  return success;
}
