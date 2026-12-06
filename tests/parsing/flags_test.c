#include <assert.h>
#include <libflags/flags.h>
#include <libflags/config/keys.h>
#include <libflags/storage.h>
#include <libflags/commands.h>
#include <libflags/values.h>
#include <libflags/config.h>
#include <libflags/completions/completions.h>
#include <libflags/manpage/manpage.h>
#include <libflags/levenshtein.h>
#include <libflags/builder.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct {
  bool verbose;
  const char *file;
  int positional_count;
} values_t;

typedef struct {
  char name[32];
} fixed_values_t;

typedef struct {
  flags_decibel_t volume;
  flags_percent_t coverage;
} semantic_values_t;

typedef struct {
  int value;
  float ratio;
} narrow_values_t;

static char command_diagnostic[256];

static void capture_command_diagnostic(const flags_log_event_t *event, void *user_data) {
  (void)user_data;
  if (event && event->message)
    snprintf(command_diagnostic, sizeof(command_diagnostic), "%s", event->message);
}

static void apply_custom_value(flags_context_t *context, const char *name, const flags_value_t *old_value, const flags_value_t *new_value, void *user_data) {
  (void)name;
  (void)old_value;
  (void)user_data;
  int *destination = flags_context_storage(context);
  *destination = atoi(new_value->string);
}

static bool count_positional(flags_context_t *context, const char *text, void *user_data) {
  (void)context;
  (void)text;
  int *count = user_data;
  ++*count;
  return true;
}

int libflags_parsing_contract(void) {
  const char *suggestion_candidates[] = {"server", "serve", "client", NULL};
  assert(!strcmp(levenshtein_find_similar("servr", suggestion_candidates), "server"));

  char key[64];
  assert(flags_config_make_toml_key("Network", "bind-address", key, sizeof(key)));
  assert(!strcmp(key, "network.bind_address"));
  assert(flags_config_make_cli_flag("bind-address", key, sizeof(key)));
  assert(!strcmp(key, "--bind-address"));

  int stored = 3;
  int initial = 2;
  assert(flags_storage_is_set(FLAGS_TYPE_INT64, &stored, sizeof(stored), &initial, sizeof(initial)));
  assert(flags_storage_apply_text(FLAGS_TYPE_INT64, &stored, sizeof(stored), "7"));
  assert(stored == 7);
  const flags_lookup_entry_t lookup[] = {{"AUTO", 4}, {"manual", 9}, {NULL, 0}};
  assert(flags_parse_lookup("auto", lookup, &stored));
  assert(stored == 4);

  fixed_values_t fixed_values = {0};
  static const flags_option_spec_t fixed_option = {.name = "name", .type = FLAGS_TYPE_STRING, .storage_offset = offsetof(fixed_values_t, name), .storage_size = sizeof fixed_values.name};
  const flags_schema_t fixed_schema = {.options = &fixed_option, .option_count = 1};
  flags_context_t *fixed_context = flags_create(&fixed_schema, &fixed_values, sizeof fixed_values);
  flags_value_t fixed_text = {.string = "fixed value"};
  assert(fixed_context && flags_set(fixed_context, "name", &fixed_text, FLAGS_SOURCE_RUNTIME));
  flags_value_t fixed_read = {0};
  assert(flags_get(fixed_context, "name", &fixed_read) && !strcmp(fixed_read.string, "fixed value"));
  flags_destroy(fixed_context);

  flags_schema_builder_t *builder = flags_schema_builder_create();
  flags_option_spec_t builder_option = {.name = "builder-option", .type = FLAGS_TYPE_BOOL};
  assert(builder && flags_schema_builder_add_option(builder, &builder_option));
  const flags_schema_t *built_schema = flags_schema_builder_schema(builder);
  assert(built_schema && built_schema->option_count == 1);
  flags_schema_builder_destroy(builder);
  int64_t large_integer = 0;
  const flags_option_spec_t integer_option = {.name = "integer", .type = FLAGS_TYPE_INT64, .argument_requirement = FLAGS_ARGUMENT_REQUIRED, .storage_offset = 0, .storage_size = sizeof large_integer};
  const flags_schema_t integer_schema = {.options = &integer_option, .option_count = 1};
  flags_context_t *integer_context = flags_create(&integer_schema, &large_integer, sizeof large_integer);
  assert(integer_context && flags_set_text(integer_context, "integer", "9223372036854770000", FLAGS_SOURCE_COMMAND_LINE));
  assert(large_integer == INT64_C(9223372036854770000));
  flags_destroy(integer_context);

  uint16_t port = 0;
  const flags_option_spec_t port_option = {.name = "port",
                                           .type = FLAGS_TYPE_PORT,
                                           .argument_requirement = FLAGS_ARGUMENT_REQUIRED,
                                           .storage_offset = 0,
                                           .storage_size = sizeof port};
  const flags_schema_t port_schema = {.options = &port_option, .option_count = 1};
  flags_context_t *port_context = flags_create(&port_schema, &port, sizeof port);
  flags_parse_result_t port_result;
  char *inline_port[] = {"prog", "--port=27224"};
  assert(port_context && flags_parse(port_context, 2, inline_port, &port_result) && port == 27224);
  port = 0;
  char *separate_port[] = {"prog", "--port", "27224"};
  assert(flags_parse(port_context, 3, separate_port, &port_result) && port == 27224);
  char *missing_port[] = {"prog", "--port"};
  assert(!flags_parse(port_context, 2, missing_port, &port_result));
  flags_destroy(port_context);

  narrow_values_t narrow_values = {0};
  const flags_option_spec_t narrow_options[] = {{.name = "value", .type = FLAGS_TYPE_INT64, .storage_offset = offsetof(narrow_values_t, value), .storage_size = sizeof narrow_values.value},
                                                {.name = "ratio", .type = FLAGS_TYPE_DOUBLE, .storage_offset = offsetof(narrow_values_t, ratio), .storage_size = sizeof narrow_values.ratio}};
  const flags_schema_t narrow_schema = {.options = narrow_options, .option_count = 2};
  flags_context_t *narrow_context = flags_create(&narrow_schema, &narrow_values, sizeof narrow_values);
  assert(narrow_context && flags_set_text(narrow_context, "value", "123456", FLAGS_SOURCE_CONFIG));
  assert(flags_set_text(narrow_context, "ratio", "1.25", FLAGS_SOURCE_CONFIG));
  assert(narrow_values.value == 123456 && narrow_values.ratio == 1.25f);
  flags_destroy(narrow_context);
  values_t v = {0};
  static const char *const verbose_aliases[] = {"debug"};
  static const flags_option_spec_t o[] = {{.name = "verbose",
                                           .aliases = verbose_aliases,
                                           .alias_count = 1,
                                           .short_name = 'v',
                                           .type = FLAGS_TYPE_BOOL,
                                           .argument_requirement = FLAGS_ARGUMENT_NONE,
                                           .dash_behavior = FLAGS_DASH_LITERAL,
                                           .storage_offset = offsetof(values_t, verbose),
                                           .storage_size = sizeof(bool)},
                                          {.name = "file",
                                           .short_name = 'f',
                                           .type = FLAGS_TYPE_STRING,
                                           .argument_requirement = FLAGS_ARGUMENT_REQUIRED,
                                           .dash_behavior = FLAGS_DASH_STDIN,
                                           .storage_offset = offsetof(values_t, file),
                                           .storage_size = sizeof(char *),
                                           .dynamic_string = true}};
  const flags_positional_spec_t positionals[] = {{.name = "files", .metavar = "FILE...", .arity = FLAGS_POSITIONAL_ZERO_OR_MORE, .parse = count_positional, .user_data = &v.positional_count}};
  flags_schema_t s = {o, 2, positionals, 1, FLAGS_POSITIONAL_STOP};
  flags_context_t *c = flags_create(&s, &v, sizeof v);
  char *a[] = {"prog", "--file", "-", "--", "-literal", "--bad"};
  flags_parse_result_t r;
  assert(flags_parse(c, 6, a, &r));
  assert(r.options_ended);
  assert(r.positional_argc == 2 && v.positional_count == 2);
  assert(!strcmp(r.positional_argv[0], "-literal"));
  assert(!strcmp(v.file, "-"));
  assert(flags_parse_positionals(c, 0, NULL));
  struct timespec last_read;
  flags_value_t read_value;
  assert(flags_get(c, "verbose", &read_value) && flags_last_read_at(c, "verbose", &last_read));
  int direct_positional_count = 0;
  const flags_positional_spec_t direct_positionals[] = {
      {.name = "items", .metavar = "ITEM...", .arity = FLAGS_POSITIONAL_ONE_OR_MORE, .parse = count_positional, .user_data = &direct_positional_count}};
  flags_schema_t direct_schema = {NULL, 0, direct_positionals, 1, FLAGS_POSITIONAL_STOP};
  flags_context_t *direct_context = flags_create(&direct_schema, NULL, 0);
  char *direct_argv[] = {"first", "second"};
  assert(direct_context && flags_parse_positionals(direct_context, 2, direct_argv));
  assert(direct_positional_count == 2);
  flags_destroy(direct_context);
  values_t optional_values = {0};
  static const flags_option_spec_t optional_option[] = {
      {.name = "label", .type = FLAGS_TYPE_BOOL, .argument_requirement = FLAGS_ARGUMENT_OPTIONAL, .storage_offset = offsetof(values_t, verbose), .storage_size = sizeof(bool)}};
  static const flags_positional_spec_t optional_positionals[] = {{.name = "rest", .arity = FLAGS_POSITIONAL_ZERO_OR_MORE}};
  flags_schema_t optional_schema = {optional_option, 1, optional_positionals, 1, FLAGS_POSITIONAL_PERMUTE};
  flags_context_t *optional_context = flags_create(&optional_schema, &optional_values, sizeof optional_values);
  char *optional_argv[] = {"prog", "--label", "--", "-literal"};
  assert(optional_context && flags_parse(optional_context, 4, optional_argv, &r));
  assert(r.options_ended && r.positional_argc == 1 && !strcmp(r.positional_argv[0], "-literal"));
  char *mixed_argv[] = {"prog", "first", "--label", "false", "second", "--", "--literal"};
  assert(flags_parse(optional_context, 7, mixed_argv, &r));
  assert(!optional_values.verbose && r.options_ended && r.positional_argc == 3);
  assert(!strcmp(r.positional_argv[0], "first") && !strcmp(r.positional_argv[1], "second") && !strcmp(r.positional_argv[2], "--literal"));
  flags_destroy(optional_context);
  flags_stream_value_t sv;
  assert(flags_classify_stream(&o[1], "-", &sv) && sv.kind == FLAGS_STREAM_STDIN);
  flags_option_spec_t stdout_option = o[1];
  stdout_option.dash_behavior = FLAGS_DASH_STDOUT;
  assert(flags_classify_stream(&stdout_option, "-", &sv) && sv.kind == FLAGS_STREAM_STDOUT);
  stdout_option.dash_behavior = FLAGS_DASH_NOT_ALLOWED;
  assert(!flags_classify_stream(&stdout_option, "-", &sv));
  flags_environment_config_t environment = {.prefix = "TEST_", .derive_names = true};
  assert(flags_set_environment_config(c, &environment));
  environment.prefix = "MUTATED_";
  char environment_name[64];
  assert(flags_environment_name(c, "file", environment_name, sizeof(environment_name)));
  assert(!strcmp(environment_name, "TEST_FILE"));
  assert(flags_derive_environment_name("ASCII_CHAT_", "render-file", environment_name, sizeof(environment_name)));
  assert(!strcmp(environment_name, "ASCII_CHAT_RENDER_FILE"));
  flags_value_t config_file = {.string = "quoted\\path\nnext\tline"};
  assert(flags_set(c, "file", &config_file, FLAGS_SOURCE_RUNTIME));
  assert(flags_config_write_toml(c, "libflags-test.toml"));
  values_t config_values = {0};
  flags_context_t *config_context = flags_create(&s, &config_values, sizeof config_values);
  assert(config_context && flags_config_load_toml(config_context, "libflags-test.toml"));
  assert(config_values.file && !strcmp(config_values.file, config_file.string));
  flags_destroy_preserving_storage(config_context);
  assert(config_values.file && !strcmp(config_values.file, config_file.string));
  free((void *)config_values.file);
  remove("libflags-test.toml");
  flags_value_t precedence = {.boolean = true};
  assert(flags_set(c, "verbose", &precedence, FLAGS_SOURCE_ENVIRONMENT));
  precedence.boolean = false;
  assert(flags_set(c, "verbose", &precedence, FLAGS_SOURCE_CONFIG));
  assert(flags_set(c, "verbose", &precedence, FLAGS_SOURCE_COMMAND_LINE));
  precedence.boolean = true;
  assert(!flags_set(c, "verbose", &precedence, FLAGS_SOURCE_ENVIRONMENT));
  assert(flags_parse(c, 2, (char *[]){"prog", "--debug"}, &r));
  assert(flags_was_explicitly_set(c, "verbose"));
  bool dependency_values[2] = {false, false};
  const flags_option_spec_t dependency_options[] = {
      {.name = "secure", .type = FLAGS_TYPE_BOOL, .argument_requirement = FLAGS_ARGUMENT_NONE, .storage_offset = 0, .storage_size = sizeof(bool)},
      {.name = "identity", .type = FLAGS_TYPE_BOOL, .argument_requirement = FLAGS_ARGUMENT_NONE, .storage_offset = sizeof(bool), .storage_size = sizeof(bool)}};
  const flags_dependency_t dependency = {.option_name = "secure", .related_option = "identity", .type = FLAGS_DEPENDENCY_REQUIRES};
  const flags_schema_t dependency_schema = {.options = dependency_options, .option_count = 2, .dependencies = &dependency, .dependency_count = 1};
  flags_context_t *dependency_context = flags_create(&dependency_schema, dependency_values, sizeof dependency_values);
  assert(dependency_context);
  assert(flags_set_text(dependency_context, "secure", NULL, FLAGS_SOURCE_COMMAND_LINE));
  assert(!flags_validate(dependency_context));
  assert(flags_set_text(dependency_context, "identity", NULL, FLAGS_SOURCE_COMMAND_LINE));
  assert(flags_validate(dependency_context));
  flags_destroy(dependency_context);
  int custom_value = 0;
  const flags_option_spec_t custom_option = {.name = "custom", .type = FLAGS_TYPE_CUSTOM, .behavior = FLAGS_BEHAVIOR_CALLBACK, .storage_offset = 0, .storage_size = 0, .on_change = apply_custom_value};
  const flags_schema_t custom_schema = {.options = &custom_option, .option_count = 1};
  flags_context_t *custom_context = flags_create(&custom_schema, &custom_value, sizeof custom_value);
  assert(custom_context && flags_set_text(custom_context, "custom", "42", FLAGS_SOURCE_COMMAND_LINE));
  assert(custom_value == 42);
  flags_destroy(custom_context);
  const char *generated_path = "libflags-generated.txt";
  FILE *generated = fopen(generated_path, "w+b");
  assert(generated);
  assert(flags_completion_write(&s, "example", FLAGS_COMPLETION_BASH, generated));
  fflush(generated);
  rewind(generated);
  char completion_text[4096] = {0};
  assert(fread(completion_text, 1, sizeof(completion_text) - 1, generated) > 0);
  assert(strstr(completion_text, "-v") != NULL);
  assert(strstr(completion_text, "--debug") != NULL);
  assert(flags_manpage_write(&s, &(flags_manpage_metadata_t){.program_name = "example"}, generated));
  fclose(generated);
  remove(generated_path);
  flags_command_t *root = flags_command_create(NULL, "ascii-chat", "root");
  flags_command_t *mirror = flags_command_create(root, "mirror", "mirror mode");
  assert(root && mirror && flags_command_set_default(root, mirror));
  assert(flags_command_set_implicit_for_option(root, mirror, "file"));
  static const flags_option_spec_t command_port_option = {.name = "port", .argument_requirement = FLAGS_ARGUMENT_REQUIRED};
  static const flags_option_spec_t command_file_option = {.name = "file", .short_name = 'f', .argument_requirement = FLAGS_ARGUMENT_REQUIRED};
  assert(flags_command_add_option(root, &command_port_option));
  assert(flags_command_add_option(mirror, &command_file_option));
  char *command_argv[] = {"prog", "--", "mirror"};
  int command_index = -1;
  bool used_default = false;
  assert(flags_resolve_command(root, 3, command_argv, &command_index, &used_default) == mirror);
  assert(used_default && command_index == -1);
  char *implicit_argv[] = {"prog", "--file", "movie.mp4"};
  flags_command_resolution_t resolution;
  assert(flags_resolve_command_ex(root, 3, implicit_argv, &resolution));
  assert(resolution.command == mirror && resolution.used_implicit_command && !resolution.options_ended);
  char *short_implicit_argv[] = {"prog", "-f", "movie.mp4"};
  assert(flags_resolve_command_ex(root, 3, short_implicit_argv, &resolution));
  assert(resolution.command == mirror && resolution.used_implicit_command && resolution.first_positional_index == -1);
  flags_command_t *client = flags_command_create(root, "client", "client mode");
  static const flags_option_spec_t shared_option = {.name = "shared"};
  static const flags_option_spec_t override_option = {.name = "port", .description = "client port"};
  assert(flags_command_add_option(root, &shared_option));
  assert(flags_command_add_option(client, &override_option));
  const flags_option_spec_t **command_options = NULL;
  size_t command_option_count = 0;
  assert(flags_command_collect_options(client, &command_options, &command_option_count));
  assert(command_option_count == 2);
  assert(command_options[0] == &override_option || command_options[1] == &override_option);
  flags_command_free_options(command_options);
  char *explicit_argv[] = {"prog", "--port", "8080", "client"};
  assert(client && flags_resolve_command_ex(root, 4, explicit_argv, &resolution));
  assert(resolution.command == client && resolution.command_index == 3);
  assert(resolution.first_positional_index == 3);
  static const flags_schema_t command_schema = {0};
  flags_context_t *command_context = flags_create(&command_schema, NULL, 0);
  assert(command_context);
  assert(flags_set_logging(command_context, &(flags_logging_config_t){.callback = capture_command_diagnostic}));
  char *late_binary_argv[] = {"prog", "client", "--port", "8080"};
  assert(flags_resolve_command_ex(root, 4, late_binary_argv, &resolution));
  assert(flags_command_validate_order(command_context, root, 4, late_binary_argv, &resolution));
  char *root_only_argv[] = {"prog", "client", "--shared"};
  assert(flags_resolve_command_ex(root, 3, root_only_argv, &resolution));
  command_diagnostic[0] = '\0';
  assert(!flags_command_validate_order(command_context, root, 3, root_only_argv, &resolution));
  assert(strstr(command_diagnostic, "--shared") && strstr(command_diagnostic, "client"));
  flags_destroy(command_context);
  char *stdin_argv[] = {"prog", "-"};
  assert(flags_resolve_command_ex(root, 2, stdin_argv, &resolution));
  assert(resolution.command == mirror);
  assert(resolution.first_positional_index == 1);
  assert(!resolution.options_ended);
  char *unknown_argv[] = {"prog", "unknown"};
  assert(flags_resolve_command_ex(root, 2, unknown_argv, &resolution));
  assert(resolution.command == root && !resolution.used_default_command);
  flags_command_destroy(root);
  bool enabled = false;
  uint64_t duration = 0;
  uint64_t size = 0;
  flags_decibel_t decibel = {0};
  assert(flags_parse_bool_relaxed("ON", &enabled) && enabled);
  assert(flags_parse_duration("500ms", &duration) && duration == 500000000ULL);
  assert(flags_parse_size("4KiB", &size) && size == 4096ULL);
  assert(flags_parse_size("0.5 Mb", &size) && size == 500000ULL);
  assert(flags_parse_size("1024 Bits", &size) && size == 128ULL);
  assert(!flags_parse_size("1 mB", &size) && size == 128ULL);
  assert(!flags_parse_size("18446744073709551616", &size));
  platform_data_size_t wide = {0};
  assert(flags_parse_size_wide("999999 Yottabytes", &wide));
  assert(strcmp(wide.bytes, "999999000000000000000000000000") == 0);
  assert(flags_parse_decibel_or_auto("auto", &decibel) && decibel.automatic);
  flags_percent_t percent = {0};
  assert(flags_parse_percent_or_auto("auto", &percent) && percent.automatic);
  assert(flags_parse_percent_or_auto("37.5", &percent) && !percent.automatic && percent.value == 37.5);
  semantic_values_t semantic_values = {0};
  static const flags_option_spec_t semantic_options[] = {
      {.name = "volume", .type = FLAGS_TYPE_DECIBEL, .storage_offset = offsetof(semantic_values_t, volume), .storage_size = sizeof(flags_decibel_t)},
      {.name = "coverage", .type = FLAGS_TYPE_PERCENT, .storage_offset = offsetof(semantic_values_t, coverage), .storage_size = sizeof(flags_percent_t)},
  };
  const flags_schema_t semantic_schema = {.options = semantic_options, .option_count = 2};
  flags_context_t *semantic_context = flags_create(&semantic_schema, &semantic_values, sizeof semantic_values);
  assert(semantic_context && flags_set_text(semantic_context, "volume", "auto", FLAGS_SOURCE_RUNTIME));
  assert(semantic_values.volume.automatic);
  assert(flags_set_text(semantic_context, "coverage", "37.5", FLAGS_SOURCE_RUNTIME));
  assert(!semantic_values.coverage.automatic && semantic_values.coverage.value == 37.5);
  flags_destroy(semantic_context);
  flags_string_list_t strings = {0};
  assert(flags_parse_string_list("one, two ,three", &strings) && strings.count == 3);
  assert(!strcmp(strings.items[1], "two"));
  flags_free_string_list(&strings);
  flags_int_list_t integers = {0};
  assert(flags_parse_int_list("1, -2, 3", &integers) && integers.count == 3 && integers.items[1] == -2);
  flags_free_int_list(&integers);
  flags_value_t update_value = {.boolean = true};
  flags_update_t update = {.name = "verbose", .value = update_value};
  uint64_t revision = 0;
  assert(flags_runtime_apply_batch(c, &update, 1, flags_runtime_revision(c), FLAGS_SOURCE_RUNTIME, &revision));
  assert(v.verbose && revision == flags_runtime_revision(c));
  assert(!flags_runtime_apply(c, "verbose", &(flags_value_t){.boolean = false}, revision - 1, FLAGS_SOURCE_RUNTIME, NULL));
  assert(v.verbose);
  uint64_t elapsed = 0;
  struct timespec changed_at;
  assert(flags_last_changed_at(c, "verbose", &changed_at));
  assert(flags_time_since_change(c, "verbose", &elapsed));
  flags_update_t failed_updates[] = {{.name = "verbose", .value = {.boolean = false}}, {.name = "missing", .value = {.boolean = false}}};
  assert(!flags_runtime_apply_batch(c, failed_updates, 2, flags_runtime_revision(c), FLAGS_SOURCE_RUNTIME, NULL));
  assert(v.verbose);
  static const flags_option_spec_t regex_option = {
      .name = "token", .type = FLAGS_TYPE_STRING, .dynamic_string = true, .storage_offset = 0, .storage_size = sizeof(char *), .validation_regex = "^[a-z]+$"};
  char *token = NULL;
  flags_schema_t regex_schema = {.options = &regex_option, .option_count = 1};
  flags_context_t *regex_context = flags_create(&regex_schema, &token, sizeof(token));
  assert(regex_context);
  assert(!flags_runtime_apply_batch(regex_context, &(flags_update_t){.name = "token", .value = {.string = "123"}}, 1, flags_runtime_revision(regex_context), FLAGS_SOURCE_RUNTIME, NULL));
  assert(token == NULL);
  flags_destroy(regex_context);
  assert(!flags_runtime_apply(c, "verbose", &(flags_value_t){.boolean = false}, flags_runtime_revision(c), FLAGS_SOURCE_DEFAULT, NULL));
  assert(v.verbose);
  flags_destroy(c);
  return 0;
}
