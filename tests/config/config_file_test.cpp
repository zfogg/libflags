#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <string>

extern "C" {
#include <libflags/config.h>
}

namespace {

struct ConfigValues {
  bool enabled = false;
  int64_t count = 0;
  uint64_t limit = 0;
  int64_t port = 0;
  double ratio = 0;
  flags_percent_t coverage{};
  uint64_t mode = 0;
  char *label = nullptr;
};

constexpr const char *modes[] = {"quiet", "loud"};
constexpr flags_option_spec_t options[] = {
    {.name = "enabled", .type = FLAGS_TYPE_BOOL, .storage_offset = offsetof(ConfigValues, enabled), .storage_size = sizeof(bool)},
    {.name = "count", .type = FLAGS_TYPE_INT64, .storage_offset = offsetof(ConfigValues, count), .storage_size = sizeof(int64_t)},
    {.name = "limit", .type = FLAGS_TYPE_UINT64, .storage_offset = offsetof(ConfigValues, limit), .storage_size = sizeof(uint64_t)},
    {.name = "port", .config_key = "network.port", .type = FLAGS_TYPE_PORT, .storage_offset = offsetof(ConfigValues, port), .storage_size = sizeof(int64_t)},
    {.name = "ratio", .config_key = "render.detail.ratio", .type = FLAGS_TYPE_DOUBLE, .storage_offset = offsetof(ConfigValues, ratio), .storage_size = sizeof(double)},
    {.name = "coverage", .config_key = "render.coverage", .type = FLAGS_TYPE_PERCENT, .storage_offset = offsetof(ConfigValues, coverage), .storage_size = sizeof(flags_percent_t)},
    {.name = "mode", .type = FLAGS_TYPE_ENUM, .storage_offset = offsetof(ConfigValues, mode), .storage_size = sizeof(uint64_t), .enum_values = modes, .enum_value_count = 2},
    {.name = "label", .config_key = "render.detail.label", .type = FLAGS_TYPE_STRING, .storage_offset = offsetof(ConfigValues, label), .storage_size = sizeof(char *), .dynamic_string = true},
};
constexpr flags_schema_t schema = {.options = options, .option_count = sizeof(options) / sizeof(*options)};
constexpr flags_option_spec_t shared_options[] = {options[0], options[1], options[3], options[4], options[7]};
constexpr flags_schema_t shared_schema = {.options = shared_options, .option_count = sizeof(shared_options) / sizeof(*shared_options)};

struct ConfigContext {
  ConfigValues values;
  std::unique_ptr<flags_context_t, decltype(&flags_destroy)> context;

  explicit ConfigContext(const flags_schema_t &spec = schema) : context(flags_create(&spec, &values, sizeof(values)), flags_destroy) {}
};

struct ConfigOutput {
  std::string path;

  ~ConfigOutput() {
    std::error_code error;
    std::filesystem::remove(path, error);
  }
};

std::string fixture(const char *name) {
  return std::string(LIBFLAGS_CONFIG_FIXTURES) + '/' + name;
}

} // namespace

TEST_CASE("A schema with no options writes loadable JSON and YAML mappings", "[config]") {
  const auto format = GENERATE(FLAGS_CONFIG_JSON, FLAGS_CONFIG_YAML);
  const flags_schema_t empty_schema{};
  std::unique_ptr<flags_context_t, decltype(&flags_destroy)> context{flags_create(&empty_schema, nullptr, 0), flags_destroy};
  REQUIRE(context);
  ConfigOutput output{"libflags-unified-empty"};
  REQUIRE(flags_config_write(context.get(), output.path.c_str(), format));
  std::ifstream file(output.path);
  std::string first_line;
  REQUIRE(std::getline(file, first_line));
  CHECK(first_line.starts_with(format == FLAGS_CONFIG_YAML ? "---" : "{"));
  REQUIRE(flags_config_load(context.get(), output.path.c_str(), format));
}

TEST_CASE("Unified config round trips scalar values and preserves CLI precedence", "[config]") {
  const char *extension = GENERATE(".toml", ".JSON", ".yaml", ".YML");
  CAPTURE(extension);
  ConfigOutput output{std::string("libflags-unified") + extension};
  ConfigContext source(shared_schema);
  REQUIRE(source.context);
  REQUIRE(flags_set_text(source.context.get(), "enabled", "true", FLAGS_SOURCE_CONFIG));
  REQUIRE(flags_set_text(source.context.get(), "count", "-15", FLAGS_SOURCE_CONFIG));
  REQUIRE(flags_set_text(source.context.get(), "port", "8500", FLAGS_SOURCE_CONFIG));
  REQUIRE(flags_set_text(source.context.get(), "ratio", "1.25", FLAGS_SOURCE_CONFIG));
  REQUIRE(flags_set_text(source.context.get(), "label", "quoted \"value\"", FLAGS_SOURCE_CONFIG));
  REQUIRE(flags_config_write(source.context.get(), output.path.c_str(), FLAGS_CONFIG_AUTO));

  ConfigContext target(shared_schema);
  REQUIRE(target.context);
  REQUIRE(flags_set_text(target.context.get(), "port", "9000", FLAGS_SOURCE_COMMAND_LINE));
  REQUIRE(flags_config_load(target.context.get(), output.path.c_str(), FLAGS_CONFIG_AUTO));
  CHECK(target.values.enabled);
  CHECK(target.values.count == -15);
  CHECK(target.values.port == 9000);
  CHECK(target.values.ratio == 1.25);
  REQUIRE(target.values.label);
  CHECK(std::string(target.values.label) == "quoted \"value\"");
}

TEST_CASE("Explicit config formats work with an extensionless path", "[config]") {
  auto format = GENERATE(FLAGS_CONFIG_TOML, FLAGS_CONFIG_JSON, FLAGS_CONFIG_YAML);
  CHECK(flags_config_format_from_name("YML") == FLAGS_CONFIG_YAML);
  ConfigOutput output{"libflags-explicit-config"};
  ConfigContext source(shared_schema);
  REQUIRE(source.context);
  REQUIRE(flags_set_text(source.context.get(), "label", "extensionless", FLAGS_SOURCE_CONFIG));
  CHECK_FALSE(flags_config_write(source.context.get(), output.path.c_str(), FLAGS_CONFIG_AUTO));
  CHECK_FALSE(flags_config_load(source.context.get(), "-", FLAGS_CONFIG_AUTO));
  REQUIRE(flags_config_write(source.context.get(), output.path.c_str(), format));

  ConfigContext target(shared_schema);
  REQUIRE(target.context);
  CHECK_FALSE(flags_config_load(target.context.get(), output.path.c_str(), FLAGS_CONFIG_AUTO));
  REQUIRE(flags_config_load(target.context.get(), output.path.c_str(), format));
  REQUIRE(target.values.label);
  CHECK(std::string(target.values.label) == "extensionless");
}

TEST_CASE("YAML config reads a single nested mapping and writes typed values", "[yaml][config]") {
  ConfigContext input;
  REQUIRE(input.context);
  REQUIRE(flags_config_load_yaml(input.context.get(), fixture("valid.yaml").c_str()));

  CHECK(input.values.enabled);
  CHECK(input.values.count == std::numeric_limits<int64_t>::min());
  CHECK(input.values.limit == std::numeric_limits<uint64_t>::max());
  CHECK(input.values.port == 65535);
  CHECK(input.values.ratio == 1.2345678901234567);
  CHECK(input.values.coverage.automatic);
  CHECK(input.values.mode == 1);
  REQUIRE(input.values.label);
  CHECK(std::string(input.values.label) == "hello\n\"world\"");

  ConfigOutput output{"libflags-config-round-trip.yaml"};
  REQUIRE(flags_config_write_yaml(input.context.get(), output.path.c_str()));
  {
    std::ifstream file(output.path);
    std::string first_line;
    REQUIRE(std::getline(file, first_line));
    CHECK(first_line.find("enabled") != std::string::npos);
  }
  ConfigContext restored;
  REQUIRE(restored.context);
  REQUIRE(flags_config_load_yaml(restored.context.get(), output.path.c_str()));
  CHECK(restored.values.enabled);
  CHECK(restored.values.count == input.values.count);
  CHECK(restored.values.limit == input.values.limit);
  CHECK(restored.values.port == input.values.port);
  CHECK(restored.values.ratio == input.values.ratio);
  CHECK(restored.values.coverage.automatic);
  CHECK(restored.values.mode == input.values.mode);
  REQUIRE(restored.values.label);
  CHECK(std::string(restored.values.label) == input.values.label);
}

TEST_CASE("YAML config preserves explicit values", "[yaml][config]") {
  ConfigContext config;
  REQUIRE(config.context);
  REQUIRE(flags_set_text(config.context.get(), "port", "4444", FLAGS_SOURCE_COMMAND_LINE));
  REQUIRE(flags_config_load_yaml(config.context.get(), fixture("valid.yaml").c_str()));
  CHECK(config.values.port == 4444);
  CHECK(config.values.enabled);
  CHECK(flags_was_explicitly_set(config.context.get(), "label"));
}

TEST_CASE("YAML config rejects invalid streams and values", "[yaml][config]") {
  const char *name = GENERATE("malformed.yaml", "non-object.yaml", "multiple.yaml", "duplicate.yaml", "wrong-type.yaml", "out-of-range.yaml", "embedded-nul.yaml", "missing.yaml");
  CAPTURE(name);
  ConfigContext config;
  REQUIRE(config.context);
  CHECK_FALSE(flags_config_load_yaml(config.context.get(), fixture(name).c_str()));
  CHECK_FALSE(config.values.enabled);
  CHECK(config.values.count == 0);
  CHECK(config.values.label == nullptr);
}

TEST_CASE("JSON config applies nested schema keys and preserves explicit values", "[json][config]") {
  ConfigContext config;
  REQUIRE(config.context);
  REQUIRE(flags_set_text(config.context.get(), "port", "4444", FLAGS_SOURCE_COMMAND_LINE));
  REQUIRE(flags_config_load_json(config.context.get(), fixture("valid.json").c_str()));

  CHECK(config.values.enabled);
  CHECK(config.values.count == std::numeric_limits<int64_t>::min());
  CHECK(config.values.limit == std::numeric_limits<uint64_t>::max());
  CHECK(config.values.port == 4444);
  CHECK(config.values.ratio == 2.0);
  CHECK(config.values.coverage.automatic);
  CHECK(config.values.mode == 1);
  REQUIRE(config.values.label);
  CHECK(std::string(config.values.label) == "hello\n\"world\"");
  CHECK(flags_was_explicitly_set(config.context.get(), "label"));
}

TEST_CASE("JSON config round trips typed scalars through a file", "[json][config]") {
  ConfigContext original;
  REQUIRE(original.context);
  REQUIRE(flags_config_load_json(original.context.get(), fixture("valid.json").c_str()));

  ConfigOutput output{"libflags-config-round-trip.json"};
  REQUIRE(flags_config_write_json(original.context.get(), output.path.c_str()));
  ConfigContext restored;
  REQUIRE(restored.context);
  REQUIRE(flags_config_load_json(restored.context.get(), output.path.c_str()));

  CHECK(restored.values.enabled == original.values.enabled);
  CHECK(restored.values.count == original.values.count);
  CHECK(restored.values.limit == original.values.limit);
  CHECK(restored.values.port == 65535);
  CHECK(restored.values.ratio == original.values.ratio);
  CHECK(restored.values.coverage.automatic);
  CHECK(restored.values.mode == original.values.mode);
  REQUIRE(restored.values.label);
  CHECK(std::string(restored.values.label) == original.values.label);
}

TEST_CASE("JSON config rejects invalid documents and scalar values", "[json][config]") {
  const char *name = GENERATE("malformed.json", "non-object.json", "wrong-type.json", "out-of-range.json", "embedded-nul.json", "missing.json");
  CAPTURE(name);
  ConfigContext config;
  REQUIRE(config.context);
  CHECK_FALSE(flags_config_load_json(config.context.get(), fixture(name).c_str()));
  CHECK_FALSE(config.values.enabled);
  CHECK(config.values.count == 0);
  CHECK(config.values.label == nullptr);
}
