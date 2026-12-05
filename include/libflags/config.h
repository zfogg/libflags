/** @file
 * @brief Generic TOML, JSON, and YAML configuration import/export for a flags context.
 */
#pragma once
#include <libflags/flags.h>

/**
 * @brief Imports matching dotted TOML keys with configuration precedence.
 * @param context Context whose schema and storage receive the values.
 * @param path TOML path, or `-` for standard input.
 * @return `true` when the document is valid and applied.
 */
bool flags_config_load_toml(flags_context_t *context, const char *path);
/**
 * @brief Writes the currently bound scalar values as a TOML document.
 * @param context Context whose values are serialized.
 * @param path Output path, or `-` for standard output.
 * @return `true` when the document was written successfully.
 */
bool flags_config_write_toml(const flags_context_t *context, const char *path);

/**
 * @brief Imports matching keys from a JSON object with configuration precedence.
 *
 * Dotted schema keys address nested objects. Unknown keys and options already
 * explicitly set in the context are ignored. Values are applied in schema order.
 * @param context Context whose schema and storage receive the values.
 * @param path JSON path, or `-` for standard input.
 * @return `true` when the document is valid and applied.
 */
bool flags_config_load_json(flags_context_t *context, const char *path);

/**
 * @brief Writes bound scalar values as a JSON object using schema config keys.
 *
 * Includes booleans, signed and unsigned integers, ports, durations, sizes,
 * rates, floating-point values, percentages, decibels, enums, and strings.
 * @param context Context whose values are serialized.
 * @param path Output path, or `-` for standard output.
 * @return `true` when the document was written successfully.
 */
bool flags_config_write_json(const flags_context_t *context, const char *path);

/**
 * @brief Imports a single YAML 1.2 configuration mapping.
 *
 * Dotted schema keys select nested mappings. Unknown keys and options already
 * explicitly set in the context are ignored. Values are applied in schema order.
 * Duplicate keys encountered while resolving an option cause the load to fail.
 * @param context Context whose schema and storage receive the values.
 * @param path YAML path, or `-` for standard input.
 * @return `true` when the document is valid and applied.
 */
bool flags_config_load_yaml(flags_context_t *context, const char *path);

/**
 * @brief Writes bound scalar values as a YAML mapping using schema config keys.
 * @param context Context whose values are serialized.
 * @param path Output path, or `-` for standard output.
 * @return `true` when the document was written successfully.
 */
bool flags_config_write_yaml(const flags_context_t *context, const char *path);
