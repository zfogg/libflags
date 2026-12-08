/** @file
 * @brief Generic command-line help rendering.
 */
#pragma once
#include <libflags/api.h>

#include <stdio.h>
#include <libflags/flags.h>

/**
 * @brief Writes the generic option portion of a help document.
 * @param schema Option schema to render.
 * @param program_name Program name shown in the heading.
 * @param description Optional program description.
 * @param output Destination stream owned by the caller.
 * @return `true` when all output was written successfully.
 * @note Commands, modes, positional prose, and application-specific sections
 *       remain the caller's responsibility.
 */
FLAGS_API bool flags_help_write_options(const flags_schema_t *schema, const char *program_name, const char *description, FILE *output);

/** Writes named option groups in order of first appearance in the schema. */
FLAGS_API bool flags_help_write_grouped_options(const flags_schema_t *schema, const char *program_name, const char *description, FILE *output);

/** Presentation settings for the rich help writers. The caller owns the stream
 * and resolves terminal and command-line preferences before rendering. */
typedef struct flags_help_style {
  FILE *output;
  unsigned columns; /**< Available columns. Zero uses 80. */
  bool color;       /**< Emit ANSI SGR colors. */
  bool utf8;        /**< Use Unicode decoration. Caller text is copied as supplied. */
} flags_help_style_t;

/** Writes a title and optional one-line description, followed by a blank line. */
FLAGS_API bool flags_help_write_title(const flags_help_style_t *style, const char *title, const char *description);

/** Writes a section heading. */
FLAGS_API bool flags_help_write_section(const flags_help_style_t *style, const char *heading);

/** Writes a labeled entry with a wrapped description. Pass NULL for a prose entry. */
FLAGS_API bool flags_help_write_entry(const flags_help_style_t *style, const char *label, const char *description);

/** Writes option groups from a schema using the rich help style. Can follow
 * any number of caller-supplied sections written with the functions above. */
FLAGS_API bool flags_help_write_schema(const flags_help_style_t *style, const flags_schema_t *schema);
