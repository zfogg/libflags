#pragma once

#include <libflags/config.h>

bool flags_config_load_json_scoped(flags_context_t *context, const char *path, const char *scope);
bool flags_config_load_yaml_scoped(flags_context_t *context, const char *path, const char *scope);
bool flags_config_set_text(flags_context_t *context, const flags_option_spec_t *option, const char *text);
bool flags_config_write_bytes(const char *path, const char *data, size_t size);
char *flags_config_serialize_json(const flags_context_t *context, size_t *size);
