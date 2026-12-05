#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <filesystem>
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

struct ConfigContext {
  ConfigValues values;
  std::unique_ptr<flags_context_t, decltype(&flags_destroy)> context{flags_create(&schema, &values, sizeof(values)), flags_destroy};
};

struct ConfigOutput {
  const char *path = "libflags-config-round-trip.json";

  ~ConfigOutput() {
    std::error_code error;
    std::filesystem::remove(path, error);
  }
};

std::string fixture(const char *name) {
  return std::string(LIBFLAGS_CONFIG_FIXTURES) + '/' + name;
}

} // namespace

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

  ConfigOutput output;
  REQUIRE(flags_config_write_json(original.context.get(), output.path));
  ConfigContext restored;
  REQUIRE(restored.context);
  REQUIRE(flags_config_load_json(restored.context.get(), output.path));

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
