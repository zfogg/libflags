#include <libflags/flags.h>
#include "internal/context.h"
#include "validation.h"
#include <libflags/values.h>
#include <libplatform/mutex.h>
#include <libplatform/system.h>
#include <libplatform/time.h>
#include <libplatform/util/string.h>

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int flags_source_priority(flags_source_t source) {
  switch (source) {
  case FLAGS_SOURCE_DEFAULT:
    return 0;
  case FLAGS_SOURCE_ENVIRONMENT:
    return 1;
  case FLAGS_SOURCE_CONFIG:
    return 2;
  case FLAGS_SOURCE_COMMAND_LINE:
    return 3;
  case FLAGS_SOURCE_RUNTIME:
    return 4;
  case FLAGS_SOURCE_CALLBACK:
    return 5;
  }
  return -1;
}

/** Finds an option by its canonical long name. */
static size_t flags_find(const flags_schema_t *schema, const char *name) {
  for (size_t i = 0; i < schema->option_count; ++i) {
    const flags_option_spec_t *option = &schema->options[i];
    if (strcmp(option->name, name) == 0)
      return i;
    for (size_t alias = 0; alias < option->alias_count; ++alias)
      if (option->aliases[alias] && strcmp(option->aliases[alias], name) == 0)
        return i;
  }
  return SIZE_MAX;
}

/** Records a monotonic change point for elapsed-time metadata. */
static void flags_now(struct timespec *out) {
  time_ns_to_timespec(time_get_ns(), out);
}

/** Returns the byte size required by a schema type. */
static size_t flags_type_size(const flags_option_spec_t *option) {
  if (option->type == FLAGS_TYPE_BOOL)
    return sizeof(bool);
  if (option->type == FLAGS_TYPE_INT64 || option->type == FLAGS_TYPE_PORT)
    return sizeof(int64_t);
  if (option->type == FLAGS_TYPE_UINT64 || option->type == FLAGS_TYPE_DURATION || option->type == FLAGS_TYPE_SIZE || option->type == FLAGS_TYPE_RATE)
    return sizeof(uint64_t);
  if (option->type == FLAGS_TYPE_DOUBLE)
    return sizeof(double);
  if (option->type == FLAGS_TYPE_PERCENT || option->type == FLAGS_TYPE_DECIBEL)
    return sizeof(flags_semantic_number_t);
  return sizeof(char *);
}

/** Returns the smallest storage width accepted for integer-compatible fields. */
static size_t flags_type_min_size(const flags_option_spec_t *option) {
  if ((option->behavior == FLAGS_BEHAVIOR_CALLBACK || option->behavior == FLAGS_BEHAVIOR_ACTION) && option->storage_size == 0)
    return 0;
  if (option->type == FLAGS_TYPE_STRING && !option->dynamic_string)
    return sizeof(char);
  if (option->type == FLAGS_TYPE_INT64 || option->type == FLAGS_TYPE_PORT)
    return sizeof(int8_t);
  if (option->type == FLAGS_TYPE_UINT64 || option->type == FLAGS_TYPE_DURATION || option->type == FLAGS_TYPE_SIZE || option->type == FLAGS_TYPE_RATE)
    return sizeof(uint8_t);
  if (option->type == FLAGS_TYPE_DOUBLE)
    return sizeof(float);
  return flags_type_size(option);
}

static void flags_store_value(void *destination, size_t size, flags_value_type_t type, const flags_value_t *value) {
  if (type == FLAGS_TYPE_INT64 && size < sizeof(value->integer)) {
    int32_t narrowed = (int32_t)value->integer;
    memcpy(destination, &narrowed, size);
  } else if (type == FLAGS_TYPE_UINT64 && size < sizeof(value->unsigned_integer)) {
    uint32_t narrowed = (uint32_t)value->unsigned_integer;
    memcpy(destination, &narrowed, size);
  } else if ((type == FLAGS_TYPE_DOUBLE || type == FLAGS_TYPE_PERCENT || type == FLAGS_TYPE_DECIBEL) && size == sizeof(float)) {
    float narrowed = (float)value->number;
    memcpy(destination, &narrowed, sizeof(narrowed));
  } else {
    memcpy(destination, value, size);
  }
}

static void flags_load_value(flags_value_t *value, const void *source, size_t size, flags_value_type_t type) {
  memset(value, 0, sizeof(*value));
  if (type == FLAGS_TYPE_INT64 && size < sizeof(value->integer)) {
    int32_t narrowed = 0;
    memcpy(&narrowed, source, size);
    value->integer = narrowed;
  } else if (type == FLAGS_TYPE_UINT64 && size < sizeof(value->unsigned_integer)) {
    uint32_t narrowed = 0;
    memcpy(&narrowed, source, size);
    value->unsigned_integer = narrowed;
  } else if ((type == FLAGS_TYPE_DOUBLE || type == FLAGS_TYPE_PERCENT || type == FLAGS_TYPE_DECIBEL) && size == sizeof(float)) {
    float narrowed = 0.0f;
    memcpy(&narrowed, source, sizeof(narrowed));
    value->number = narrowed;
  } else {
    memcpy(value, source, size < sizeof(*value) ? size : sizeof(*value));
  }
}

flags_context_t *flags_create(const flags_schema_t *schema, void *storage, size_t storage_size) {
  if (!schema || (!storage && storage_size != 0))
    return NULL;
  flags_context_t *context = calloc(1, sizeof(*context));
  if (!context)
    return NULL;
  context->schema = schema;
  context->storage = storage;
  context->storage_size = storage_size;
  if (mutex_init(&context->mutex, "libflags_context") != 0) {
    free(context);
    return NULL;
  }
  if (schema->option_count) {
    context->stats = calloc(schema->option_count, sizeof(*context->stats));
    if (!context->stats) {
      mutex_destroy(&context->mutex);
      free(context);
      return NULL;
    }
  }
  return context;
}

const flags_schema_t *flags_context_schema(const flags_context_t *context) {
  return context ? context->schema : NULL;
}

void flags_destroy(flags_context_t *context) {
  if (!context)
    return;
  for (size_t i = 0; i < context->schema->option_count; ++i) {
    const flags_option_spec_t *option = &context->schema->options[i];
    if (!context->preserve_storage && option->dynamic_string && option->storage_size == sizeof(char *)) {
      char **value = (char **)((char *)context->storage + option->storage_offset);
      free(*value);
      *value = NULL;
    }
  }
  mutex_destroy(&context->mutex);
  free(context->environment_prefix);
  free(context->stats);
  free(context);
}

void flags_destroy_preserving_storage(flags_context_t *context) {
  if (!context)
    return;
  context->preserve_storage = true;
  flags_destroy(context);
}

static bool flags_validate_storage(const flags_context_t *context) {
  if (!context || !context->schema)
    return false;
  for (size_t i = 0; i < context->schema->option_count; ++i) {
    const flags_option_spec_t *option = &context->schema->options[i];
    if (option->storage_offset > context->storage_size || option->storage_size > context->storage_size - option->storage_offset || option->storage_size < flags_type_min_size(option))
      return false;
  }
  return true;
}

bool flags_validate(const flags_context_t *context) {
  if (!flags_validate_storage(context))
    return false;
  for (size_t i = 0; i < context->schema->dependency_count; ++i) {
    const flags_dependency_t *dependency = &context->schema->dependencies[i];
    bool active = flags_was_explicitly_set(context, dependency->option_name);
    bool related = flags_was_explicitly_set(context, dependency->related_option);
    if (!active)
      continue;
    if ((dependency->type == FLAGS_DEPENDENCY_REQUIRES && !related) || (dependency->type == FLAGS_DEPENDENCY_CONFLICTS && related))
      return false;
  }
  return true;
}

bool flags_validate_explicit(const flags_context_t *context,
                             flags_explicit_validate_callback_t callback,
                             void *user_data, char *error, size_t error_size) {
  if (!context || !callback || !flags_validate_storage(context))
    return false;
  for (size_t i = 0; i < context->schema->option_count; ++i) {
    const flags_option_spec_t *option = &context->schema->options[i];
    if (flags_was_explicitly_set(context, option->name) &&
        !callback(context, option, user_data, error, error_size))
      return false;
  }
  return true;
}

static bool flags_option_matches(const flags_option_spec_t *option,
                                 const char *name) {
  if (!option || !name)
    return false;
  if (strcmp(option->name, name) == 0 ||
      (option->short_name && name[0] == option->short_name && !name[1]))
    return true;
  for (size_t i = 0; i < option->alias_count; ++i)
    if (option->aliases[i] && strcmp(option->aliases[i], name) == 0)
      return true;
  return false;
}

bool flags_report_parse_error(const flags_context_t *context, int argc,
                              char **argv, char *error, size_t error_size) {
  const flags_schema_t *schema = flags_context_schema(context);
  if (!schema || !argv || argc < 0 || !error || error_size == 0)
    return false;
  for (int i = 1; i < argc && strcmp(argv[i], "--") != 0; ++i) {
    const char *arg = argv[i];
    if (arg[0] != '-' || !arg[1])
      continue;
    const char *name_start = arg + (arg[1] == '-' ? 2 : 1);
    const char *equals = strchr(name_start, '=');
    size_t length = equals ? (size_t)(equals - name_start) : strlen(name_start);
    char name[256];
    if (length >= sizeof(name)) {
      snprintf(error, error_size, "Option name is too long");
      return false;
    }
    memcpy(name, name_start, length);
    name[length] = '\0';
    const flags_option_spec_t *option = NULL;
    for (size_t j = 0; j < schema->option_count; ++j)
      if (flags_option_matches(&schema->options[j], name)) {
        option = &schema->options[j];
        break;
      }
    if (!option) {
      snprintf(error, error_size, "Unknown option: %.*s",
               (int)(name_start - arg + length), arg);
      return false;
    }
    const char *value = equals ? equals + 1 : NULL;
    if (!value && option->argument_requirement != FLAGS_ARGUMENT_NONE) {
      if (i + 1 < argc && strcmp(argv[i + 1], "--") != 0 &&
          (option->argument_requirement == FLAGS_ARGUMENT_REQUIRED ||
           argv[i + 1][0] != '-'))
        value = argv[++i];
      else if (option->argument_requirement == FLAGS_ARGUMENT_REQUIRED) {
        snprintf(error, error_size, "Option --%s requires a value", option->name);
        return false;
      }
    }
    flags_value_t unused = {0};
    if (value && !option->parse &&
        !flags_parse_text(context, option->name, value, &unused)) {
      snprintf(error, error_size, "Invalid value for option --%s", option->name);
      return false;
    }
  }
  snprintf(error, error_size, "Failed to parse command-line options");
  return false;
}

void *flags_context_storage(flags_context_t *context) {
  return context ? context->storage : NULL;
}

bool flags_set_defaults(flags_context_t *context) {
  if (!flags_validate_storage(context))
    return false;
  for (size_t i = 0; i < context->schema->option_count; ++i) {
    const flags_option_spec_t *option = &context->schema->options[i];
    if (!option->default_value)
      continue;
    flags_value_t value = {0};
    memcpy(&value, option->default_value, option->storage_size < sizeof(value) ? option->storage_size : sizeof(value));
    if (!flags_set(context, option->name, &value, FLAGS_SOURCE_DEFAULT))
      return false;
    context->stats[i].explicitly_set = false;
    context->stats[i].changed_from_default = false;
    context->stats[i].source = FLAGS_SOURCE_DEFAULT;
    context->stats[i].change_count = 0;
    context->stats[i].write_count = 0;
  }
  return true;
}

bool flags_classify_stream(const flags_option_spec_t *option, const char *text, flags_stream_value_t *out) {
  if (!option || !text || !out)
    return false;
  out->text = text;
  out->kind = FLAGS_STREAM_FILE;
  if (strcmp(text, "-") != 0)
    return true;
  switch (option->dash_behavior) {
  case FLAGS_DASH_NOT_ALLOWED:
    return false;
  case FLAGS_DASH_STDIN:
    out->kind = FLAGS_STREAM_STDIN;
    break;
  case FLAGS_DASH_STDOUT:
    out->kind = FLAGS_STREAM_STDOUT;
    break;
  default:
    break;
  }
  return true;
}

bool flags_set(flags_context_t *context, const char *name, const flags_value_t *value, flags_source_t source) {
  if (!context || !name || !value || !flags_validate_storage(context))
    return false;
  size_t index = flags_find(context->schema, name);
  if (index == SIZE_MAX)
    return false;
  const flags_option_spec_t *option = &context->schema->options[index];
  if (option->validation_regex && (option->type != FLAGS_TYPE_STRING || !value->string || !libflags_validate_regex(value->string, option->validation_regex, option->validation_regex_options)))
    return false;
  if (mutex_lock(&context->mutex) != 0)
    return false;
  ++context->stats[index].write_count;
  if (flags_source_priority(source) < flags_source_priority(context->stats[index].source)) {
    mutex_unlock(&context->mutex);
    return false;
  }
  if (option->validate && !option->validate(context, name, value, NULL, 0, option->user_data)) {
    mutex_unlock(&context->mutex);
    return false;
  }
  void *destination = (char *)context->storage + option->storage_offset;
  flags_value_t old = {0};
  memcpy(&old, destination, option->storage_size < sizeof(old) ? option->storage_size : sizeof(old));
  if (option->type == FLAGS_TYPE_STRING && option->dynamic_string && option->storage_size == sizeof(char *)) {
    char **target = destination;
    char *copy = platform_strdup(value->string);
    if (value->string && !copy) {
      mutex_unlock(&context->mutex);
      return false;
    }
    free(*target);
    *target = copy;
  } else if (option->type == FLAGS_TYPE_STRING) {
    if (option->storage_size == 0) {
      mutex_unlock(&context->mutex);
      return false;
    }
    const char *text = value->string ? value->string : "";
    size_t length = strlen(text);
    if (length >= option->storage_size)
      length = option->storage_size - 1;
    memcpy(destination, text, length);
    ((char *)destination)[length] = '\0';
  } else if (option->storage_size != 0) {
    flags_store_value(destination, option->storage_size, option->type, value);
  }
  context->stats[index].explicitly_set = source != FLAGS_SOURCE_DEFAULT;
  context->stats[index].changed_from_default = source != FLAGS_SOURCE_DEFAULT;
  context->stats[index].source = source;
  ++context->stats[index].change_count;
  ++context->revision;
  flags_now(&context->stats[index].last_changed);
  mutex_unlock(&context->mutex);
  if (option->on_change)
    option->on_change(context, name, &old, value, option->user_data);
  return true;
}

bool flags_get(const flags_context_t *context, const char *name, flags_value_t *out) {
  if (!context || !name || !out)
    return false;
  size_t index = flags_find(context->schema, name);
  if (index == SIZE_MAX)
    return false;
  const flags_option_spec_t *option = &context->schema->options[index];
  if (mutex_lock(&((flags_context_t *)context)->mutex) != 0)
    return false;
  const void *source = (const char *)context->storage + option->storage_offset;
  if (option->type == FLAGS_TYPE_STRING && !option->dynamic_string)
    out->string = source;
  else
    flags_load_value(out, source, option->storage_size, option->type);
  ++((flags_context_t *)context)->stats[index].read_count;
  flags_now(&((flags_context_t *)context)->stats[index].last_read);
  mutex_unlock(&((flags_context_t *)context)->mutex);
  return true;
}

bool flags_get_string(const flags_context_t *context, const char *name, char **out) {
  if (!out)
    return false;
  flags_value_t value = {0};
  if (!flags_get(context, name, &value))
    return false;
  *out = platform_strdup(value.string);
  return value.string == NULL || *out != NULL;
}

static const flags_option_spec_t *flags_lookup(const flags_schema_t *schema, const char *name) {
  for (size_t i = 0; i < schema->option_count; ++i) {
    const flags_option_spec_t *option = &schema->options[i];
    if (strcmp(option->name, name) == 0 || (option->short_name && name[0] == option->short_name && name[1] == '\0'))
      return option;
    for (size_t alias = 0; alias < option->alias_count; ++alias)
      if (option->aliases[alias] && strcmp(option->aliases[alias], name) == 0)
        return option;
  }
  return NULL;
}

static bool flags_parse_value(flags_context_t *context, const flags_option_spec_t *option, const char *text, flags_value_t *out) {
  if (option->parse)
    return option->parse(context, text, out, option->user_data);
  char *end = NULL;
  switch (option->type) {
  case FLAGS_TYPE_BOOL:
    return flags_parse_bool_relaxed(text, &out->boolean);
  case FLAGS_TYPE_INT64:
    errno = 0;
    out->integer = strtoll(text, &end, 10);
    return errno != ERANGE && end != text && *end == '\0';
  case FLAGS_TYPE_PORT: {
    uint16_t port = 0;
    if (!flags_parse_port(text, &port))
      return false;
    out->integer = port;
    return true;
  }
  case FLAGS_TYPE_DURATION:
    return flags_parse_duration(text, &out->unsigned_integer);
  case FLAGS_TYPE_UINT64:
    if (!*text || text[strspn(text, "0123456789")])
      return false;
    errno = 0;
    out->unsigned_integer = strtoull(text, &end, 10);
    return errno != ERANGE && *end == '\0';
  case FLAGS_TYPE_SIZE:
  case FLAGS_TYPE_RATE:
    return flags_parse_size(text, &out->unsigned_integer);
  case FLAGS_TYPE_DOUBLE:
    out->number = strtod(text, &end);
    return end != text && *end == '\0';
  case FLAGS_TYPE_PERCENT:
    return flags_parse_percent_or_auto(text, &out->percent);
  case FLAGS_TYPE_ENUM: {
    size_t index = 0;
    if (!flags_parse_enum(text, option->enum_values, option->enum_value_count, &index))
      return false;
    out->unsigned_integer = index;
    return true;
  }
  case FLAGS_TYPE_DECIBEL: {
    return flags_parse_decibel_or_auto(text, &out->decibel);
  }
  default:
    out->string = text;
    return true;
  }
}

bool flags_parse_text(const flags_context_t *context, const char *name, const char *text, flags_value_t *value) {
  if (!context || !name || !text || !value)
    return false;
  const flags_option_spec_t *option = flags_lookup(context->schema, name);
  return option && flags_parse_value((flags_context_t *)context, option, text, value);
}

bool flags_set_text(flags_context_t *context, const char *name, const char *text, flags_source_t source) {
  flags_value_t value = {0};
  const flags_option_spec_t *option = context && name ? flags_lookup(context->schema, name) : NULL;
  if (!text && option && option->type == FLAGS_TYPE_BOOL && option->argument_requirement == FLAGS_ARGUMENT_NONE) {
    if (!flags_get(context, name, &value))
      return false;
    value.boolean = !value.boolean;
    return flags_set(context, name, &value, source);
  }
  return flags_parse_text(context, name, text, &value) && flags_set(context, name, &value, source);
}

static bool flags_apply_positional_specs(flags_context_t *context, const flags_parse_result_t *result) {
  size_t offset = 0;
  for (size_t i = 0; i < context->schema->positional_count; ++i) {
    const flags_positional_spec_t *spec = &context->schema->positionals[i];
    size_t remaining = (size_t)result->positional_argc - offset;
    size_t count = 0;
    switch (spec->arity) {
    case FLAGS_POSITIONAL_OPTIONAL:
      count = remaining > 0 ? 1 : 0;
      break;
    case FLAGS_POSITIONAL_REQUIRED:
      if (remaining == 0)
        return false;
      count = 1;
      break;
    case FLAGS_POSITIONAL_ZERO_OR_MORE:
      count = remaining;
      break;
    case FLAGS_POSITIONAL_ONE_OR_MORE:
      if (remaining == 0)
        return false;
      count = remaining;
      break;
    }
    for (size_t j = 0; j < count; ++j)
      if (spec->parse && !spec->parse(context, result->positional_argv[offset + j], spec->user_data))
        return false;
    offset += count;
  }
  return offset == (size_t)result->positional_argc;
}

bool flags_parse_positionals(flags_context_t *context, int argc, char **argv) {
  if (!context || argc < 0 || (argc > 0 && !argv))
    return false;
  flags_parse_result_t result = {.positional_argc = argc, .positional_argv = argv, .first_positional_index = 0};
  return flags_apply_positional_specs(context, &result);
}

bool flags_parse(flags_context_t *context, int argc, char **argv, flags_parse_result_t *result) {
  if (!context || !result)
    return false;
  memset(result, 0, sizeof(*result));
  bool ended = false;
  int first = argc;
  int positional_count = 0;
  for (int i = 1; i < argc; ++i) {
    char *argument = argv[i];
    if (!ended && strcmp(argument, "--") == 0) {
      ended = true;
      if (first == argc)
        first = i + 1;
      continue;
    }
    if (!ended && argument[0] == '-' && argument[1] != '\0') {
      const char *name = argument + 1;
      if (*name == '-')
        ++name;
      char option_name[256];
      const char *equals = strchr(name, '=');
      size_t option_name_length = equals ? (size_t)(equals - name) : strlen(name);
      if (option_name_length >= sizeof(option_name))
        return false;
      memcpy(option_name, name, option_name_length);
      option_name[option_name_length] = '\0';
      const flags_option_spec_t *option = flags_lookup(context->schema, option_name);
      if (!option)
        return false;
      const char *text = equals ? equals + 1 : NULL;
      if (!text && option->argument_requirement != FLAGS_ARGUMENT_NONE) {
        if (i + 1 < argc && strcmp(argv[i + 1], "--") != 0 &&
            (option->argument_requirement == FLAGS_ARGUMENT_REQUIRED || argv[i + 1][0] != '-')) {
          text = argv[++i];
        } else if (option->argument_requirement == FLAGS_ARGUMENT_REQUIRED) {
          return false;
        }
      }
      flags_value_t value = {.boolean = true};
      bool optional_callback = option->argument_requirement == FLAGS_ARGUMENT_OPTIONAL && option->parse;
      if ((text || optional_callback) && !flags_parse_value(context, option, text, &value))
        return false;
      if (!text && option->type == FLAGS_TYPE_BOOL && option->default_operation == FLAGS_VALUE_TOGGLE) {
        flags_value_t current = {0};
        if (!flags_get(context, option->name, &current))
          return false;
        value.boolean = !current.boolean;
      }
      if (!flags_set(context, option->name, &value, FLAGS_SOURCE_COMMAND_LINE))
        return false;
      continue;
    }
    if (context->schema->argument_order == FLAGS_POSITIONAL_PERMUTE) {
      int target = 1 + positional_count++;
      memmove(&argv[target + 1], &argv[target], (size_t)(i - target) * sizeof(*argv));
      argv[target] = argument;
      continue;
    }
    if (first == argc && !ended && context->schema->argument_order == FLAGS_POSITIONAL_ONLY_AFTER_TERMINATOR)
      continue;
    if (first == argc)
      first = i;
    if (!ended && context->schema->argument_order == FLAGS_POSITIONAL_STOP)
      break;
  }
  result->options_ended = ended;
  result->first_positional_index = first;
  result->positional_argc = first == argc ? 0 : argc - first;
  result->positional_argv = first == argc ? NULL : &argv[first];
  if (context->schema->argument_order == FLAGS_POSITIONAL_PERMUTE) {
    result->first_positional_index = positional_count ? 1 : argc;
    result->positional_argc = positional_count;
    result->positional_argv = positional_count ? &argv[1] : NULL;
  }
  return flags_apply_positional_specs(context, result);
}

bool flags_split_arguments(int argc, char **argv, flags_parse_result_t *result) {
  if (argc < 0 || !result || (argc > 0 && !argv))
    return false;
  memset(result, 0, sizeof(*result));
  int first = argc;
  bool ended = false;
  for (int i = 1; i < argc; ++i) {
    if (!ended && strcmp(argv[i], "--") == 0) {
      ended = true;
      first = i + 1;
      break;
    }
    if (!ended && argv[i][0] == '-' && argv[i][1] != '\0')
      continue;
    first = i;
    break;
  }
  result->options_ended = ended;
  result->first_positional_index = first;
  result->positional_argc = first == argc ? 0 : argc - first;
  result->positional_argv = first == argc ? NULL : &argv[first];
  return true;
}

bool flags_was_explicitly_set(const flags_context_t *context, const char *name) {
  size_t i = context ? flags_find(context->schema, name) : SIZE_MAX;
  return i != SIZE_MAX && context->stats[i].explicitly_set;
}

uint64_t flags_change_count(const flags_context_t *context, const char *name) {
  size_t i = context ? flags_find(context->schema, name) : SIZE_MAX;
  return i == SIZE_MAX ? 0 : context->stats[i].change_count;
}

bool flags_changed_from_default(const flags_context_t *context, const char *name) {
  size_t i = context ? flags_find(context->schema, name) : SIZE_MAX;
  return i != SIZE_MAX && context->stats[i].changed_from_default;
}

uint64_t flags_read_count(const flags_context_t *context, const char *name) {
  size_t i = context ? flags_find(context->schema, name) : SIZE_MAX;
  return i == SIZE_MAX ? 0 : context->stats[i].read_count;
}

uint64_t flags_write_count(const flags_context_t *context, const char *name) {
  size_t i = context ? flags_find(context->schema, name) : SIZE_MAX;
  return i == SIZE_MAX ? 0 : context->stats[i].write_count;
}

bool flags_last_changed_at(const flags_context_t *context, const char *name, struct timespec *out) {
  size_t i = context ? flags_find(context->schema, name) : SIZE_MAX;
  if (i == SIZE_MAX || !out || context->stats[i].change_count == 0)
    return false;
  *out = context->stats[i].last_changed;
  return true;
}

bool flags_last_read_at(const flags_context_t *context, const char *name, struct timespec *out) {
  size_t i = context ? flags_find(context->schema, name) : SIZE_MAX;
  if (i == SIZE_MAX || !out || context->stats[i].read_count == 0)
    return false;
  *out = context->stats[i].last_read;
  return true;
}

bool flags_time_since_change(const flags_context_t *context, const char *name, uint64_t *out) {
  struct timespec then;
  struct timespec now;
  if (!out || !flags_last_changed_at(context, name, &then))
    return false;
  flags_now(&now);
  if (now.tv_nsec < then.tv_nsec) {
    now.tv_nsec += 1000000000L;
    --now.tv_sec;
  }
  *out = (uint64_t)(now.tv_sec - then.tv_sec) * 1000000000ULL + (uint64_t)(now.tv_nsec - then.tv_nsec);
  return true;
}

bool flags_set_environment_config(flags_context_t *context, const flags_environment_config_t *config) {
  if (!context)
    return false;
  char *prefix = config && config->prefix ? platform_strdup(config->prefix) : NULL;
  if (config && config->prefix && !prefix)
    return false;
  if (mutex_lock(&context->mutex) != 0) {
    free(prefix);
    return false;
  }
  free(context->environment_prefix);
  context->environment_prefix = prefix;
  context->environment = config ? *config : (flags_environment_config_t){0};
  context->environment.prefix = context->environment_prefix;
  mutex_unlock(&context->mutex);
  return true;
}

bool flags_environment_name(const flags_context_t *context, const char *name, char *buffer, size_t buffer_size) {
  if (!context || !name || !buffer || buffer_size == 0)
    return false;
  size_t index = flags_find(context->schema, name);
  if (index == SIZE_MAX)
    return false;
  const flags_option_spec_t *option = &context->schema->options[index];
  const char *source = option->environment_name;
  bool derive_names = false;
  char configured_prefix[256] = {0};
  if (mutex_lock(&((flags_context_t *)context)->mutex) != 0)
    return false;
  derive_names = context->environment.derive_names;
  if (context->environment.prefix) {
    size_t prefix_length = strlen(context->environment.prefix);
    if (prefix_length >= sizeof(configured_prefix))
      prefix_length = sizeof(configured_prefix) - 1;
    memcpy(configured_prefix, context->environment.prefix, prefix_length);
    configured_prefix[prefix_length] = '\0';
  }
  mutex_unlock(&((flags_context_t *)context)->mutex);
  char derived[256];
  if (!source && derive_names) {
    if (!flags_derive_environment_name(configured_prefix, name, derived, sizeof(derived)))
      return false;
    source = derived;
  }
  if (!source || strlen(source) + 1 > buffer_size)
    return false;
  memcpy(buffer, source, strlen(source) + 1);
  return true;
}

bool flags_derive_environment_name(const char *prefix, const char *name, char *buffer, size_t buffer_size) {
  if (!prefix || !name || !buffer || buffer_size == 0)
    return false;
  size_t position = 0;
  for (size_t i = 0; prefix[i]; ++i) {
    if (position + 1 >= buffer_size)
      return false;
    buffer[position++] = prefix[i];
  }
  for (size_t i = 0; name[i]; ++i) {
    if (position + 1 >= buffer_size)
      return false;
    unsigned char character = (unsigned char)name[i];
    buffer[position++] = (char)(character == '-' ? '_' : toupper(character));
  }
  buffer[position] = '\0';
  return true;
}

bool flags_apply_environment(flags_context_t *context) {
  if (!context)
    return false;
  for (size_t i = 0; i < context->schema->option_count; ++i) {
    char name[256];
    const flags_option_spec_t *option = &context->schema->options[i];
    const char *text = NULL;
    if (flags_environment_name(context, option->name, name, sizeof(name)))
      text = platform_getenv(name);
    if (!text) {
      for (size_t alias = 0; alias < option->environment_alias_count; ++alias) {
        const char *candidate = option->environment_aliases[alias];
        if (candidate && (text = platform_getenv(candidate)) != NULL)
          break;
      }
    }
    if (!text)
      continue;
    flags_value_t value = {0};
    if (!flags_parse_value(context, option, text, &value) || !flags_set(context, option->name, &value, FLAGS_SOURCE_ENVIRONMENT))
      return false;
  }
  return true;
}

bool flags_runtime_read(const flags_context_t *context, const char *name, flags_value_t *out, uint64_t *revision) {
  if (!flags_get(context, name, out))
    return false;
  if (revision)
    *revision = flags_runtime_revision(context);
  return true;
}

bool flags_runtime_apply(flags_context_t *context, const char *name, const flags_value_t *value, uint64_t expected_revision, flags_source_t source, uint64_t *new_revision) {
  if (!context || !name || !value)
    return false;
  const flags_update_t update = {.name = name, .value = *value};
  return flags_runtime_apply_batch(context, &update, 1, expected_revision, source, new_revision);
}

uint64_t flags_runtime_revision(const flags_context_t *context) {
  if (!context)
    return 0;
  if (mutex_lock(&((flags_context_t *)context)->mutex) != 0)
    return 0;
  uint64_t revision = context->revision;
  mutex_unlock(&((flags_context_t *)context)->mutex);
  return revision;
}

bool flags_runtime_apply_batch(flags_context_t *context, const flags_update_t *updates, size_t update_count, uint64_t expected_revision, flags_source_t source, uint64_t *new_revision) {
  if (!context || (!updates && update_count != 0) || !flags_validate_storage(context))
    return false;
  const flags_option_spec_t **options = calloc(update_count, sizeof(*options));
  flags_value_t *old_values = calloc(update_count, sizeof(*old_values));
  char **owned_strings = calloc(update_count, sizeof(*owned_strings));
  if ((update_count && (!options || !old_values || !owned_strings))) {
    free(options);
    free(old_values);
    free(owned_strings);
    return false;
  }
  for (size_t i = 0; i < update_count; ++i) {
    size_t index = flags_find(context->schema, updates[i].name);
    if (index == SIZE_MAX ||
        (context->schema->options[index].validation_regex &&
         (context->schema->options[index].type != FLAGS_TYPE_STRING || !updates[i].value.string ||
          !libflags_validate_regex(updates[i].value.string, context->schema->options[index].validation_regex, context->schema->options[index].validation_regex_options))) ||
        flags_source_priority(source) < flags_source_priority(context->stats[index].source) ||
        (context->schema->options[index].validate && !context->schema->options[index].validate(context, updates[i].name, &updates[i].value, NULL, 0, context->schema->options[index].user_data))) {
      free(options);
      free(old_values);
      free(owned_strings);
      return false;
    }
    options[i] = &context->schema->options[index];
    if (options[i]->dynamic_string) {
      owned_strings[i] = platform_strdup(updates[i].value.string);
      if (updates[i].value.string && !owned_strings[i]) {
        for (size_t j = 0; j <= i; ++j)
          free(owned_strings[j]);
        free(options);
        free(old_values);
        free(owned_strings);
        return false;
      }
    }
  }
  if (mutex_lock(&context->mutex) != 0) {
    for (size_t i = 0; i < update_count; ++i)
      free(owned_strings[i]);
    free(options);
    free(old_values);
    free(owned_strings);
    return false;
  }
  if (context->revision != expected_revision) {
    mutex_unlock(&context->mutex);
    for (size_t i = 0; i < update_count; ++i)
      free(owned_strings[i]);
    free(options);
    free(old_values);
    free(owned_strings);
    return false;
  }
  for (size_t i = 0; i < update_count; ++i) {
    size_t index = (size_t)(options[i] - context->schema->options);
    if (flags_source_priority(source) < flags_source_priority(context->stats[index].source)) {
      mutex_unlock(&context->mutex);
      for (size_t j = 0; j < update_count; ++j)
        free(owned_strings[j]);
      free(options);
      free(old_values);
      free(owned_strings);
      return false;
    }
  }
  for (size_t i = 0; i < update_count; ++i) {
    void *destination = (char *)context->storage + options[i]->storage_offset;
    memcpy(&old_values[i], destination, options[i]->storage_size < sizeof(old_values[i]) ? options[i]->storage_size : sizeof(old_values[i]));
    if (options[i]->dynamic_string) {
      char **target = destination;
      *target = owned_strings[i];
      owned_strings[i] = NULL;
    } else {
      memcpy(destination, &updates[i].value, options[i]->storage_size);
    }
    size_t index = (size_t)(options[i] - context->schema->options);
    context->stats[index].explicitly_set = source != FLAGS_SOURCE_DEFAULT;
    context->stats[index].changed_from_default = source != FLAGS_SOURCE_DEFAULT;
    context->stats[index].source = source;
    ++context->stats[index].write_count;
    ++context->stats[index].change_count;
  }
  ++context->revision;
  uint64_t revision = context->revision;
  mutex_unlock(&context->mutex);
  for (size_t i = 0; i < update_count; ++i)
    if (options[i]->on_change)
      options[i]->on_change(context, options[i]->name, &old_values[i], &updates[i].value, options[i]->user_data);
  for (size_t i = 0; i < update_count; ++i)
    if (options[i]->dynamic_string)
      free((void *)old_values[i].string);
  for (size_t i = 0; i < update_count; ++i)
    free(owned_strings[i]);
  free(options);
  free(old_values);
  free(owned_strings);
  if (new_revision)
    *new_revision = revision;
  return true;
}
