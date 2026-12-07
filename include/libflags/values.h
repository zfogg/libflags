/** @file
 * @brief Parsers for common semantic option values.
 */
#pragma once
#include <libflags/api.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <libflags/flags.h>
#include <libplatform/size.h>

/**
 * @brief Owned list of string values parsed from comma-separated text.
 */
typedef struct flags_string_list {
  /** Allocated item strings. */
  char **items;
  /** Number of items. */
  size_t count;
} flags_string_list_t;

/**
 * @brief Owned list of signed integer values parsed from comma-separated text.
 */
typedef struct flags_int_list {
  /** Allocated integer values. */
  int64_t *items;
  /** Number of items. */
  size_t count;
} flags_int_list_t;

/** @brief One case-insensitive spelling for an integer-valued setting. */
typedef struct flags_lookup_entry {
  /** Accepted spelling. */
  const char *name;
  /** Value written when the spelling matches. */
  int value;
} flags_lookup_entry_t;

/**
 * @brief Parses a signed 32-bit decimal integer with full-string validation.
 * @param text Input text.
 * @param value Destination value.
 * @return Whether parsing succeeded without overflow.
 */
FLAGS_API bool flags_parse_int32(const char *text, int32_t *value);

/**
 * @brief Parses a decimal network port.
 * @param text Input text.
 * @param port Destination port, in the range 0 through 65535.
 * @return Whether parsing succeeded.
 */
FLAGS_API bool flags_parse_port(const char *text, uint16_t *port);

/**
 * @brief Parses true/false, yes/no, on/off, and 1/0 spellings.
 * @param text Input spelling.
 * @param value Destination value.
 * @return Whether parsing succeeded.
 */
FLAGS_API bool flags_parse_bool_relaxed(const char *text, bool *value);
/**
 * @brief Parses a finite decimal floating-point value.
 * @param text Input spelling.
 * @param value Destination value.
 * @return Whether the complete spelling was accepted.
 */
FLAGS_API bool flags_parse_double(const char *text, double *value);
/**
 * @brief Parses a duration to nanoseconds.
 * @param text Input duration.
 * @param nanoseconds Destination value.
 * @return Whether parsing succeeded.
 */
FLAGS_API bool flags_parse_duration(const char *text, uint64_t *nanoseconds);
/**
 * @brief Parses a byte size.
 * @param text Input size.
 * @param bytes Destination value.
 * @return Whether parsing succeeded.
 */
FLAGS_API bool flags_parse_size(const char *text, uint64_t *bytes);

/** Parse a size without narrowing the byte count to 64 bits. */
FLAGS_API bool flags_parse_size_wide(const char *text, platform_data_size_t *bytes);
/**
 * @brief Parses one spelling from an enum table.
 * @param text Input spelling.
 * @param values Enum spellings.
 * @param value_count Number of spellings.
 * @param index Destination index.
 * @return Whether parsing succeeded.
 */
FLAGS_API bool flags_parse_enum(const char *text, const char *const *values, size_t value_count, size_t *index);
/**
 * @brief Looks up a case-insensitive spelling in a sentinel-terminated table.
 * @param text Input spelling.
 * @param entries Table terminated by an entry whose name is NULL.
 * @param value Destination integer.
 * @return Whether a spelling matched.
 */
FLAGS_API bool flags_parse_lookup(const char *text, const flags_lookup_entry_t *entries, int *value);
/**
 * @brief Parses a decibel value or `auto`.
 * @param text Input value.
 * @param value Destination value.
 * @return Whether parsing succeeded.
 */
FLAGS_API bool flags_parse_decibel_or_auto(const char *text, flags_decibel_t *value);
/**
 * @brief Parses a percentage or `auto`.
 * @param text Input value.
 * @param value Destination value.
 * @return Whether parsing succeeded.
 */
FLAGS_API bool flags_parse_percent_or_auto(const char *text, flags_percent_t *value);
/**
 * @brief Parses a non-empty comma-separated string list.
 * @param text Input list.
 * @param value Destination list.
 * @return Whether parsing succeeded.
 * @note The destination owns allocated items after success.
 */
FLAGS_API bool flags_parse_string_list(const char *text, flags_string_list_t *value);
/**
 * @brief Parses a non-empty comma-separated signed integer list.
 * @param text Input list.
 * @param value Destination list.
 * @return Whether parsing succeeded.
 */
FLAGS_API bool flags_parse_int_list(const char *text, flags_int_list_t *value);
/**
 * @brief Releases a string list and its items.
 * @param value List to release.
 */
FLAGS_API void flags_free_string_list(flags_string_list_t *value);
/**
 * @brief Releases an integer list.
 * @param value List to release.
 */
FLAGS_API void flags_free_int_list(flags_int_list_t *value);
