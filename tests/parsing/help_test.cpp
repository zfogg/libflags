#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <memory>
#include <string>

extern "C" {
#include <libflags/help.h>
}

TEST_CASE("Rich help composes a program's sections and schema", "[help]") {
  std::unique_ptr<FILE, decltype(&std::fclose)> output(std::tmpfile(), std::fclose);
  REQUIRE(output);
  flags_help_style_t style = {};
  style.output = output.get();
  style.columns = 26;
  SECTION("plain") {}
  SECTION("ANSI color") {
    style.color = true;
  }
  SECTION("UTF-8") {
    style.utf8 = true;
  }

  int32_t jobs = 4;
  uint16_t retries = 101;
  flags_option_spec_t options[4] = {};
  options[0].name = "jobs";
  options[0].short_name = 'j';
  options[0].description = "Number of workers to start for this transfer.";
  options[0].group = "TRANSFER";
  options[0].type = FLAGS_TYPE_INT64;
  options[0].storage_size = sizeof(jobs);
  options[0].default_value = &jobs;
  options[0].argument_requirement = FLAGS_ARGUMENT_REQUIRED;
  options[0].environment_name = "FETCH_JOBS";
  options[1].name = "verbose";
  options[1].group = "OUTPUT";
  options[1].type = FLAGS_TYPE_BOOL;
  options[2].name = "retries";
  options[2].group = "TRANSFER";
  options[2].type = FLAGS_TYPE_UINT64;
  options[2].storage_size = sizeof(retries);
  options[2].default_value = &retries;
  options[2].argument_requirement = FLAGS_ARGUMENT_OPTIONAL;
  options[3].name = "token";
  options[3].group = "TRANSFER";
  options[3].type = FLAGS_TYPE_STRING;
  options[3].secret = true;
  options[3].default_value = "secret-default";
  options[3].argument_requirement = FLAGS_ARGUMENT_REQUIRED;
  flags_schema_t schema = {};
  schema.options = options;
  schema.option_count = 4;

  REQUIRE(flags_help_write_title(&style, "fetch", "Fetch a file"));
  REQUIRE(flags_help_write_section(&style, "USAGE"));
  REQUIRE(flags_help_write_entry(&style, "fetch URL", "Download a file."));
  REQUIRE(flags_help_write_schema(&style, &schema));
  std::rewind(output.get());
  std::string text;
  char line[128];
  while (std::fgets(line, sizeof(line), output.get()))
    text += line;

  CHECK((text.find("\033[") != std::string::npos) == style.color);
  CHECK((text.find("\xe2\x80\x94") != std::string::npos) == style.utf8);
  CHECK(text.find("    Number of workers to\n    start for this\n    transfer.\n") != std::string::npos);
  CHECK(text.find("(default: 4)") != std::string::npos);
  CHECK(text.find("(default: 101)") != std::string::npos);
  CHECK(text.find("secret-default") == std::string::npos);
  CHECK(text.find("(env: FETCH_JOBS)") != std::string::npos);
  CHECK(text.find("TRANSFER") < text.find("--jobs"));
  CHECK(text.find("--jobs") < text.find("--retries"));
  CHECK(text.find("--retries") < text.find("OUTPUT"));
  CHECK(text.find("OUTPUT") < text.find("--verbose"));
}
