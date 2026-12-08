#include "internal.h"

#include <cyaml.h>
#include <libplatform/filesystem.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *flags_config_read_yaml(FILE *input, size_t *size) {
  char chunk[4096];
  char *source = NULL;
  size_t capacity = 0;
  size_t count;
  *size = 0;
  while ((count = fread(chunk, 1, sizeof(chunk), input)) != 0) {
    // cyaml uses 32-bit offsets into the source buffer.
    if (count > UINT32_MAX - *size || memchr(chunk, '\0', count)) {
      free(source);
      return NULL;
    }
    if (*size + count > capacity) {
      capacity = capacity > UINT32_MAX / 2 ? UINT32_MAX : (capacity ? capacity * 2 : sizeof(chunk));
      char *grown = realloc(source, capacity);
      if (!grown) {
        free(source);
        return NULL;
      }
      source = grown;
    }
    memcpy(source + *size, chunk, count);
    *size += count;
  }
  if (ferror(input)) {
    free(source);
    return NULL;
  }
  return source;
}

static bool flags_yaml_has_nul_escape(const cyaml_doc_t *document, const cyaml_node_t *node) {
  if (node->style != CYAML_DOUBLE)
    return false;
  const char *text = cyaml_str(document, node);
  size_t length = cyaml_len(node);
  for (size_t i = 0; i + 1 < length; ++i) {
    if (text[i] != '\\')
      continue;
    char escape = text[++i];
    if (escape == '0')
      return true;
    size_t digits = escape == 'x' ? 2 : escape == 'u' ? 4 : escape == 'U' ? 8 : 0;
    if (digits && digits < length - i && memcmp(text + i + 1, "00000000", digits) == 0)
      return true;
  }
  return false;
}

static const cyaml_node_t *flags_yaml_alias_target(const cyaml_node_t *node) {
  return cyaml_is_alias(node) ? node->alias.target : node;
}

static bool flags_yaml_find_value(const cyaml_doc_t *document, const cyaml_node_t *map, const char *key, const cyaml_node_t **value) {
  *value = NULL;
  while (cyaml_is_map(map)) {
    const char *separator = strchr(key, '.');
    size_t length = separator ? (size_t)(separator - key) : strlen(key);
    const cyaml_pair_t *match = NULL;
    for (uint32_t i = 0; i < cyaml_map_len(map); ++i) {
      const cyaml_pair_t *pair = cyaml_map_at(map, i);
      const cyaml_node_t *name = flags_yaml_alias_target(pair->key);
      if (cyaml_is_scalar(name) && length != 0 && !flags_yaml_has_nul_escape(document, name) && cyaml_node_cmp_str(document, name, key, length) == 0) {
        if (match)
          return false;
        match = pair;
      }
    }
    if (!match)
      break;
    map = flags_yaml_alias_target(match->val);
    if (!separator) {
      *value = map;
      break;
    }
    key = separator + 1;
  }
  return true;
}

static bool flags_yaml_get_number(const cyaml_doc_t *document, const cyaml_node_t *node, cyaml_scalar_kind_t kind, double *number) {
  if (kind == CYAML_KIND_FLOAT)
    return cyaml_as_float(document, node, number) && isfinite(*number);
  if (kind != CYAML_KIND_INT)
    return false;
  int64_t signed_number;
  uint64_t unsigned_number;
  if (cyaml_as_int(document, node, &signed_number)) {
    *number = (double)signed_number;
    return true;
  }
  if (cyaml_as_uint(document, node, &unsigned_number)) {
    *number = (double)unsigned_number;
    return true;
  }
  return false;
}

static bool flags_yaml_apply_value(flags_context_t *context, const flags_option_spec_t *option, const cyaml_doc_t *document, const cyaml_node_t *node) {
  if (!cyaml_is_scalar(node) || flags_yaml_has_nul_escape(document, node))
    return false;
  cyaml_scalar_kind_t kind = cyaml_scalar_kind(document, node);
  if (node->tag.len) {
    if (!cyaml_span_eq(document, node->tag, "!!str") && !cyaml_span_eq(document, node->tag, "!"))
      return false;
    kind = CYAML_KIND_STRING;
  }
  if (kind == CYAML_KIND_NULL)
    return false;
  if (kind == CYAML_KIND_STRING || option->type == FLAGS_TYPE_CUSTOM) {
    char *text = cyaml_scalar_str(document, node);
    bool success = text && flags_config_set_text(context, option, text);
    free(text);
    return success;
  }

  flags_value_t value = {0};
  switch (option->type) {
  case FLAGS_TYPE_BOOL:
    if (kind != CYAML_KIND_BOOL || !cyaml_as_bool(document, node, &value.boolean))
      return false;
    break;
  case FLAGS_TYPE_INT64:
  case FLAGS_TYPE_PORT:
    if (kind != CYAML_KIND_INT || !cyaml_as_int(document, node, &value.integer))
      return false;
    if (option->type == FLAGS_TYPE_PORT && (value.integer < 0 || value.integer > UINT16_MAX))
      return false;
    break;
  case FLAGS_TYPE_UINT64:
  case FLAGS_TYPE_DURATION:
  case FLAGS_TYPE_SIZE:
  case FLAGS_TYPE_RATE:
    if (kind != CYAML_KIND_INT || !cyaml_as_uint(document, node, &value.unsigned_integer))
      return false;
    break;
  case FLAGS_TYPE_DOUBLE:
  case FLAGS_TYPE_PERCENT:
  case FLAGS_TYPE_DECIBEL:
    if (!flags_yaml_get_number(document, node, kind, &value.number))
      return false;
    break;
  default:
    return false;
  }
  return flags_set(context, option->name, &value, FLAGS_SOURCE_CONFIG);
}

bool flags_config_load_yaml(flags_context_t *context, const char *path) {
  return flags_config_load_yaml_scoped(context, path, NULL);
}

bool flags_config_load_yaml_scoped(flags_context_t *context, const char *path, const char *scope) {
  if (!context || !path)
    return false;
  FILE *input = strcmp(path, "-") == 0 ? stdin : platform_fopen("libflags_config", path, "rb");
  if (!input)
    return false;

  size_t size;
  char *source = flags_config_read_yaml(input, &size);
  if (input != stdin)
    fclose(input);
  if (!source)
    return false;

  cyaml_opts_t options = CYAML_OPTS_DEFAULT;
  options.spec = CYAML_SPEC_1_2;
  cyaml_error_t error;
  cyaml_stream_t *stream = cyaml_parse_stream(source, size, &options, &error);
  bool success = stream && stream->count == 1;
  if (success) {
    const cyaml_doc_t *document = stream->docs[0];
    const cyaml_node_t *root = cyaml_root(document);
    const cyaml_node_t *section = NULL;
    success = cyaml_is_map(root) && (!scope || flags_yaml_find_value(document, root, scope, &section));
    const flags_schema_t *schema = flags_context_schema(context);
    for (size_t i = 0; success && i < schema->option_count; ++i) {
      const flags_option_spec_t *option = &schema->options[i];
      if (flags_was_explicitly_set(context, option->name))
        continue;
      const char *key = option->config_key ? option->config_key : option->name;
      const cyaml_node_t *value;
      success = flags_yaml_find_value(document, section, key, &value);
      if (success && !value)
        success = flags_yaml_find_value(document, root, key, &value);
      if (success && value)
        success = flags_yaml_apply_value(context, option, document, value);
    }
  }
  cyaml_stream_free(stream);
  free(source);
  return success;
}

bool flags_config_write_yaml(const flags_context_t *context, const char *path) {
  if (!context || !path)
    return false;

  // JSON is valid YAML 1.2. Reuse the config serializer for key layout,
  // string quoting, and full-precision numbers, then emit YAML block mappings.
  size_t size = 0;
  char *json = flags_config_serialize_json(context, &size);
  if (!json)
    return false;
  cyaml_error_t error;
  cyaml_doc_t *document = cyaml_parse(json, size, NULL, &error);
  cyaml_emit_opts_t options = CYAML_EMIT_DEFAULT;
  options.doc_start = document && cyaml_map_len(cyaml_root(document)) == 0;
  char *yaml = document ? cyaml_emit(document, &options, &size) : NULL;
  cyaml_free(document);
  free(json);
  bool success = yaml && flags_config_write_bytes(path, yaml, size);
  free(yaml);
  return success;
}
