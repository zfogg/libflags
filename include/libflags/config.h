/** @file
 * @brief Generic TOML, JSON, and YAML configuration import/export for a flags context.
 */
#pragma once
#include <libflags/api.h>
#include <libflags/flags.h>
#include <libplatform/filesystem.h>

/** @brief File format for configuration import and export. */
typedef enum flags_config_format {
  FLAGS_CONFIG_AUTO, /**< Infer the format from the file extension. */
  FLAGS_CONFIG_TOML, /**< TOML. */
  FLAGS_CONFIG_JSON, /**< JSON. */
  FLAGS_CONFIG_YAML, /**< YAML 1.2. */
} flags_config_format_t;

/**
 * @brief Recognizes .toml, .json, .yaml, and .yml case-insensitively.
 * @param path File path to inspect.
 * @return The recognized format, or FLAGS_CONFIG_AUTO for an unknown extension.
 */
FLAGS_API flags_config_format_t flags_config_format_from_path(const char *path);

/** @brief Recognizes the format names toml, json, yaml, and yml. */
FLAGS_API flags_config_format_t flags_config_format_from_name(const char *name);

/** @brief Outcome of a configuration file search. */
typedef enum flags_config_search_result {
  FLAGS_CONFIG_SEARCH_OK, /**< Search completed, possibly with no matches. */
  FLAGS_CONFIG_SEARCH_CONFLICT, /**< Files with different extensions were found. */
  FLAGS_CONFIG_SEARCH_ERROR, /**< Search could not be completed. */
} flags_config_search_result_t;

/**
 * @brief Finds configuration files in the application's platform locations.
 * @param basename Filename without a format extension, such as `config`.
 * @param files Destination for matches in priority order, highest first. Release
 *              with config_file_list_destroy() after a successful search.
 * @param extension Optional destination for the matching lowercase extension,
 *                  including the dot, or NULL when no files were found.
 * @return Conflict if multiple supported extensions are present, including
 *         `.yaml` and `.yml`. Files with the same extension can be layered.
 */
FLAGS_API flags_config_search_result_t flags_config_discover(const char *basename, config_file_list_t *files, const char **extension);

/**
 * @brief Loads configuration in the selected format.
 * @param context Context whose schema and storage receive the values.
 * @param path Input file, or `-` for standard input with an explicit format.
 * @param format Explicit format or FLAGS_CONFIG_AUTO to infer it from @p path.
 * @return `true` on success. An unrecognized extension in AUTO mode fails.
 */
FLAGS_API bool flags_config_load(flags_context_t *context, const char *path, flags_config_format_t format);

/**
 * @brief Loads configuration with per-option overrides in a top-level section.
 * @param context Context whose schema and storage receive the values.
 * @param path Input file, or `-` for standard input with an explicit format.
 * @param format Explicit format or FLAGS_CONFIG_AUTO to infer it from @p path.
 * @param scope Top-level section name, or NULL to use only the root.
 * @return `true` on success. Each schema key is resolved in the section first
 *         and falls back to the same key at the root if absent.
 */
FLAGS_API bool flags_config_load_scoped(flags_context_t *context, const char *path, flags_config_format_t format,
                              const char *scope);

/**
 * @brief Writes configuration in the selected format.
 * @param context Context whose values are serialized.
 * @param path Output file, or `-` for standard output with an explicit format.
 * @param format Explicit format or FLAGS_CONFIG_AUTO to infer it from @p path.
 * @return `true` on success. An unrecognized extension in AUTO mode fails.
 */
FLAGS_API bool flags_config_write(const flags_context_t *context, const char *path, flags_config_format_t format);

/**
 * @brief Imports matching dotted TOML keys with configuration precedence.
 * @param context Context whose schema and storage receive the values.
 * @param path TOML path, or `-` for standard input.
 * @return `true` when the document is valid and applied.
 */
FLAGS_API bool flags_config_load_toml(flags_context_t *context, const char *path);
/**
 * @brief Writes the currently bound scalar values as a TOML document.
 * @param context Context whose values are serialized.
 * @param path Output path, or `-` for standard output.
 * @return `true` when the document was written successfully.
 */
FLAGS_API bool flags_config_write_toml(const flags_context_t *context, const char *path);

/**
 * @brief Imports matching keys from a JSON object with configuration precedence.
 *
 * Dotted schema keys address nested objects. Unknown keys and options already
 * explicitly set in the context are ignored. Values are applied in schema order.
 * @param context Context whose schema and storage receive the values.
 * @param path JSON path, or `-` for standard input.
 * @return `true` when the document is valid and applied.
 */
FLAGS_API bool flags_config_load_json(flags_context_t *context, const char *path);

/**
 * @brief Writes bound scalar values as a JSON object using schema config keys.
 *
 * Includes booleans, signed and unsigned integers, ports, durations, sizes,
 * rates, floating-point values, percentages, decibels, enums, and strings.
 * @param context Context whose values are serialized.
 * @param path Output path, or `-` for standard output.
 * @return `true` when the document was written successfully.
 */
FLAGS_API bool flags_config_write_json(const flags_context_t *context, const char *path);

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
FLAGS_API bool flags_config_load_yaml(flags_context_t *context, const char *path);

/**
 * @brief Writes bound scalar values as a YAML mapping using schema config keys.
 * @param context Context whose values are serialized.
 * @param path Output path, or `-` for standard output.
 * @return `true` when the document was written successfully.
 */
FLAGS_API bool flags_config_write_yaml(const flags_context_t *context, const char *path);
