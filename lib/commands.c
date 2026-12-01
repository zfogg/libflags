#include <libflags/commands.h>
#include <libplatform/util/string.h>

#include "internal/context.h"

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

/** Private command-tree node. */
struct flags_command {
  flags_command_t *parent;
  char *name;
  char *description;
  flags_command_t **children;
  size_t child_count;
  const flags_option_spec_t **options;
  size_t option_count;
  flags_command_t *default_command;
  struct implicit_command {
    flags_command_t *command;
    char *option_name;
  } *implicit_commands;
  size_t implicit_count;
  int (*handler)(flags_context_t *, void *);
  void *user_data;
};

flags_command_t *flags_command_create(flags_command_t *parent, const char *name, const char *description) {
  if (!name || !*name)
    return NULL;
  flags_command_t *command = calloc(1, sizeof(*command));
  if (!command)
    return NULL;
  command->parent = parent;
  command->name = platform_strdup(name);
  command->description = platform_strdup(description);
  if (!command->name || (description && !command->description)) {
    flags_command_destroy(command);
    return NULL;
  }
  if (parent) {
    flags_command_t **children = realloc(parent->children, (parent->child_count + 1) * sizeof(*children));
    if (!children) {
      flags_command_destroy(command);
      return NULL;
    }
    parent->children = children;
    parent->children[parent->child_count++] = command;
  }
  return command;
}

void flags_command_destroy(flags_command_t *command) {
  if (!command)
    return;
  for (size_t i = 0; i < command->child_count; ++i)
    flags_command_destroy(command->children[i]);
  free(command->children);
  free(command->options);
  for (size_t i = 0; i < command->implicit_count; ++i)
    free(command->implicit_commands[i].option_name);
  free(command->implicit_commands);
  free(command->name);
  free(command->description);
  free(command);
}

bool flags_command_add_option(flags_command_t *command, const flags_option_spec_t *spec) {
  if (!command || !spec || !spec->name)
    return false;
  const flags_option_spec_t **options = realloc(command->options, (command->option_count + 1) * sizeof(*options));
  if (!options)
    return false;
  command->options = options;
  command->options[command->option_count++] = spec;
  return true;
}

static bool flags_command_collect_into(const flags_command_t *command, const flags_option_spec_t ***items, size_t *count, size_t *capacity) {
  if (!command)
    return true;
  if (!flags_command_collect_into(command->parent, items, count, capacity))
    return false;
  for (size_t i = 0; i < command->option_count; ++i) {
    const flags_option_spec_t *candidate = command->options[i];
    size_t existing = SIZE_MAX;
    for (size_t j = 0; j < *count; ++j)
      if (!strcmp((*items)[j]->name, candidate->name)) {
        existing = j;
        break;
      }
    if (existing != SIZE_MAX) {
      (*items)[existing] = candidate;
      continue;
    }
    if (*count == *capacity) {
      size_t next = *capacity ? *capacity * 2 : 8;
      const flags_option_spec_t **grown = realloc((void *)*items, next * sizeof(*grown));
      if (!grown)
        return false;
      *items = grown;
      *capacity = next;
    }
    (*items)[(*count)++] = candidate;
  }
  return true;
}

bool flags_command_collect_options(const flags_command_t *command, const flags_option_spec_t ***options, size_t *count) {
  if (!command || !options || !count)
    return false;
  *options = NULL;
  *count = 0;
  size_t capacity = 0;
  if (!flags_command_collect_into(command, options, count, &capacity)) {
    free((void *)*options);
    *options = NULL;
    *count = 0;
    return false;
  }
  return true;
}

void flags_command_free_options(const flags_option_spec_t **options) {
  free((void *)options);
}

bool flags_command_set_handler(flags_command_t *command, int (*handler)(flags_context_t *, void *), void *user_data) {
  if (!command)
    return false;
  command->handler = handler;
  command->user_data = user_data;
  return true;
}

bool flags_command_set_default(flags_command_t *root, flags_command_t *command) {
  if (!root || !command)
    return false;
  for (flags_command_t *cursor = command; cursor; cursor = cursor->parent)
    if (cursor == root) {
      root->default_command = command;
      return true;
    }
  return false;
}

bool flags_command_set_implicit_for_option(flags_command_t *root, flags_command_t *command, const char *option_name) {
  if (!root || !command || !option_name || !*option_name)
    return false;
  for (flags_command_t *cursor = command; cursor; cursor = cursor->parent)
    if (cursor == root) {
      struct implicit_command *entries = realloc(root->implicit_commands, (root->implicit_count + 1) * sizeof(*entries));
      if (!entries)
        return false;
      char *copy = platform_strdup(option_name);
      if (!copy)
        return false;
      root->implicit_commands = entries;
      root->implicit_commands[root->implicit_count++] = (struct implicit_command){command, copy};
      return true;
    }
  return false;
}

static flags_command_t *find_child(flags_command_t *root, const char *name) {
  for (size_t i = 0; i < root->child_count; ++i)
    if (!strcmp(root->children[i]->name, name))
      return root->children[i];
  return NULL;
}

static const flags_option_spec_t *find_option(flags_command_t *command, const char *name, size_t length) {
  for (flags_command_t *cursor = command; cursor; cursor = cursor->parent)
    for (size_t i = 0; i < cursor->option_count; ++i) {
      const flags_option_spec_t *option = cursor->options[i];
      if (strlen(option->name) == length && strncmp(option->name, name, length) == 0)
        return option;
      if (length == 1 && option->short_name == name[0])
        return option;
    }
  return NULL;
}

static const flags_option_spec_t *find_direct_option(const flags_command_t *command, const char *name, size_t length) {
  if (!command)
    return NULL;
  for (size_t i = 0; i < command->option_count; ++i) {
    const flags_option_spec_t *option = command->options[i];
    if ((strlen(option->name) == length && strncmp(option->name, name, length) == 0) || (length == 1 && option->short_name == name[0]))
      return option;
  }
  return NULL;
}

static void report_order_error(flags_context_t *context, const char *option_name, const char *command_name) {
  if (!context || !context->logging.callback)
    return;
  char message[512];
  snprintf(message, sizeof(message), "Binary-level option '--%s' must appear before the mode '%s', not after it", option_name, command_name);
  flags_log_event_t event = {
      .message = message,
      .option_name = option_name,
      .command_name = command_name,
      .source = FLAGS_SOURCE_COMMAND_LINE,
      .revision = context->revision,
  };
  context->logging.callback(&event, context->logging.user_data);
}

bool flags_resolve_command_ex(flags_command_t *root, int argc, char **argv, flags_command_resolution_t *result) {
  if (!root || argc < 0 || (argc && !argv) || !result)
    return false;
  *result = (flags_command_resolution_t){.command = root, .command_index = -1, .used_default_command = true, .first_positional_index = -1};
  flags_command_t *command = root;
  bool ended = false;
  for (int i = 1; i < argc; ++i) {
    if (!ended && !strcmp(argv[i], "--")) {
      ended = true;
      continue;
    }
    if (ended) {
      if (result->first_positional_index < 0 && i < argc)
        result->first_positional_index = i;
      break;
    }
    /* A lone '-' is data, never an option or a command-resolution control token. */
    if (argv[i][0] == '-' && argv[i][1] != '\0') {
      const char *name = argv[i] + 1;
      if (*name == '-')
        ++name;
      const char *equals = strchr(name, '=');
      size_t length = equals ? (size_t)(equals - name) : strlen(name);
      const flags_option_spec_t *option = find_option(command, name, length);
      if (!option && command == root)
        option = find_direct_option(root->default_command, name, length);
      for (size_t j = 0; command == root && result->command_index < 0 && j < root->implicit_count; ++j)
        if ((option && !strcmp(root->implicit_commands[j].option_name, option->name)) ||
            (strlen(root->implicit_commands[j].option_name) == length && !strncmp(root->implicit_commands[j].option_name, name, length))) {
          command = root->implicit_commands[j].command;
          option = find_option(command, name, length);
          result->used_default_command = false;
          result->used_implicit_command = true;
          break;
        }
      if (option && !equals && i + 1 < argc && strcmp(argv[i + 1], "--") != 0 &&
          (option->argument_requirement == FLAGS_ARGUMENT_REQUIRED ||
           (option->argument_requirement == FLAGS_ARGUMENT_OPTIONAL && argv[i + 1][0] != '-')))
        ++i;
      continue;
    }
    if (result->first_positional_index < 0)
      result->first_positional_index = i;
    if (command == root && root->default_command && !strcmp(argv[i], "-")) {
      command = root->default_command;
      continue;
    }
    flags_command_t *child = find_child(command, argv[i]);
    if (!child) {
      result->used_default_command = false;
      break;
    }
    command = child;
    result->command_index = i;
    result->used_default_command = false;
  }
  if (command == root && root->default_command && (result->first_positional_index < 0 || ended))
    command = root->default_command;
  result->command = command;
  result->options_ended = ended;
  return true;
}

bool flags_command_validate_order(flags_context_t *context, const flags_command_t *root, int argc, char **argv, const flags_command_resolution_t *resolution) {
  if (!root || argc < 0 || (argc > 0 && !argv) || !resolution || resolution->command_index < 0)
    return true;

  for (int i = resolution->command_index + 1; i < argc; ++i) {
    const char *argument = argv[i];
    if (argument && !strcmp(argument, "--"))
      break;
    if (!argument || argument[0] != '-' || argument[1] == '\0')
      continue;
    const char *name = argument + 1;
    if (*name == '-')
      ++name;
    const char *equals = strchr(name, '=');
    size_t length = equals ? (size_t)(equals - name) : strlen(name);
    const flags_option_spec_t *option = find_direct_option(resolution->command, name, length);
    if (!option && find_direct_option(root, name, length)) {
      char option_name[128];
      size_t copy_length = length < sizeof(option_name) - 1 ? length : sizeof(option_name) - 1;
      memcpy(option_name, name, copy_length);
      option_name[copy_length] = '\0';
      report_order_error(context, option_name, flags_command_name(resolution->command));
      return false;
    }
    if (option && !equals && i + 1 < argc && strcmp(argv[i + 1], "--") != 0 &&
        (option->argument_requirement == FLAGS_ARGUMENT_REQUIRED ||
         (option->argument_requirement == FLAGS_ARGUMENT_OPTIONAL && argv[i + 1][0] != '-')))
      ++i;
  }
  return true;
}

flags_command_t *flags_resolve_command(flags_command_t *root, int argc, char **argv, int *command_index, bool *used_default) {
  flags_command_resolution_t result;
  if (!flags_resolve_command_ex(root, argc, argv, &result))
    return NULL;
  if (command_index)
    *command_index = result.command_index;
  if (used_default)
    *used_default = result.used_default_command;
  return result.command;
}

const char *flags_command_name(const flags_command_t *command) {
  return command ? command->name : NULL;
}

flags_command_t *flags_command_parent(const flags_command_t *command) {
  return command ? command->parent : NULL;
}

bool flags_command_build_argv(int argc, char **argv, int command_index, flags_command_option_classifier_fn classify, void *user_data, int *out_argc, char ***out_argv) {
  if (argc < 1 || !argv || !out_argc || !out_argv || command_index >= argc)
    return false;
  char **result = calloc((size_t)argc + 1, sizeof(*result));
  if (!result)
    return false;
  int count = 1;
  result[0] = argv[0];
  for (int i = 1; i < argc; ++i) {
    if (i == command_index)
      continue;
    bool required = false;
    bool optional = false;
    if (classify && classify(argv[i], &required, &optional, user_data)) {
      if (!strchr(argv[i], '=') && required && i + 1 < argc)
        ++i;
      else if (!strchr(argv[i], '=') && optional && i + 1 < argc && argv[i + 1][0] != '-')
        ++i;
      continue;
    }
    result[count++] = argv[i];
  }
  result[count] = NULL;
  *out_argc = count;
  *out_argv = result;
  return true;
}

void flags_command_free_argv(char **argv) {
  free(argv);
}

