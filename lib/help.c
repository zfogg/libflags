#include <libflags/help.h>
#include <libflags/format.h>
#include <libplatform/system.h>
#include <stdio.h>
#include <string.h>
#ifdef LIBFLAGS_HELP_HAS_UTF8PROC
#include <utf8proc.h>
#endif

static const char *flags_help_placeholder(const flags_option_spec_t *option) {
  if (option->metavar)
    return option->metavar;
  switch (option->type) {
  case FLAGS_TYPE_BOOL:
    return NULL;
  case FLAGS_TYPE_INT64:
  case FLAGS_TYPE_UINT64:
  case FLAGS_TYPE_PORT:
    return "INTEGER";
  case FLAGS_TYPE_DOUBLE:
    return "NUMBER";
  default:
    return "VALUE";
  }
}

static size_t flags_help_option_width(const flags_schema_t *schema) {
  size_t width = 0;
  for (size_t i = 0; i < schema->option_count; ++i) {
    const flags_option_spec_t *option = &schema->options[i];
    size_t current = strlen(option->name) + 2;
    if (option->short_name)
      current += 4;
    const char *placeholder = flags_help_placeholder(option);
    if (placeholder)
      current += strlen(placeholder) + 1;
    if (current > width)
      width = current;
  }
  return width;
}

static const char *flags_help_default(const flags_option_spec_t *option, char *buffer, size_t buffer_size) {
  if (!option->default_value || option->secret || !buffer || buffer_size == 0)
    return NULL;
  const void *value = option->default_value;
  size_t size = option->storage_size;
  bool signed_integer = option->type == FLAGS_TYPE_INT64;
  bool unsigned_integer =
      option->type == FLAGS_TYPE_PORT || option->type == FLAGS_TYPE_UINT64 || option->type == FLAGS_TYPE_DURATION || option->type == FLAGS_TYPE_SIZE || option->type == FLAGS_TYPE_RATE;
  int64_t integer;
  uint64_t unsigned_value;
  double number;
  // Promote a bound primitive before passing it to the formatter, which
  // expects the full-width parser type.
  if (size && size < sizeof(uint64_t) && (signed_integer || unsigned_integer)) {
    switch (size) {
    case sizeof(uint8_t): {
      uint8_t stored;
      memcpy(&stored, value, sizeof(stored));
      unsigned_value = stored;
      integer = (int8_t)stored;
      break;
    }
    case sizeof(uint16_t): {
      uint16_t stored;
      memcpy(&stored, value, sizeof(stored));
      unsigned_value = stored;
      integer = (int16_t)stored;
      break;
    }
    case sizeof(uint32_t): {
      uint32_t stored;
      memcpy(&stored, value, sizeof(stored));
      unsigned_value = stored;
      integer = (int32_t)stored;
      break;
    }
    default:
      return NULL;
    }
    if (option->type == FLAGS_TYPE_PORT) {
      integer = (int64_t)unsigned_value;
      value = &integer;
    } else {
      value = signed_integer ? (const void *)&integer : (const void *)&unsigned_value;
    }
  } else if (option->type == FLAGS_TYPE_DOUBLE && size && size < sizeof(double)) {
    if (size != sizeof(float))
      return NULL;
    float stored;
    memcpy(&stored, value, sizeof(stored));
    number = stored;
    value = &number;
  }
  return flags_format_default_value(option->type, value, buffer, buffer_size) > 0 ? buffer : NULL;
}

static bool write_help_heading(const flags_schema_t *schema, const char *program_name, const char *description, FILE *output) {
  if (!schema || !program_name || !output)
    return false;
  fprintf(output, "%s\n", program_name);
  if (description && *description)
    fprintf(output, "%s\n", description);
  fputc('\n', output);
  return !ferror(output);
}

static bool write_help_option(const flags_option_spec_t *option, size_t width, FILE *output) {
  char spelling[256];
  int written = option->short_name ? snprintf(spelling, sizeof(spelling), "-%c, --%s", option->short_name, option->name) : snprintf(spelling, sizeof(spelling), "--%s", option->name);
  if (written < 0 || (size_t)written >= sizeof(spelling))
    return false;
  const char *placeholder = flags_help_placeholder(option);
  if (placeholder && (size_t)written + strlen(placeholder) + 1 < sizeof(spelling)) {
    spelling[written++] = ' ';
    platform_strcpy(spelling + written, sizeof(spelling) - (size_t)written, placeholder);
  }
  char default_value[128];
  const char *default_text = flags_help_default(option, default_value, sizeof(default_value));
  fprintf(output, "  %-*s  %s%s\n", (int)width, spelling, option->description ? option->description : "Option value.", option->required ? " (required)" : "");
  if (default_text)
    fprintf(output, "  %*s  (default: %s)\n", (int)width, "", default_text);
  return !ferror(output);
}

bool flags_help_write_options(const flags_schema_t *schema, const char *program_name, const char *description, FILE *output) {
  if (!write_help_heading(schema, program_name, description, output))
    return false;
  size_t width = flags_help_option_width(schema);
  for (size_t i = 0; i < schema->option_count; ++i)
    if (!write_help_option(&schema->options[i], width, output))
      return false;
  return true;
}

static const char *option_group(const flags_option_spec_t *option) {
  return option->group && *option->group ? option->group : "OPTIONS";
}

static bool write_rich_option(const flags_help_style_t *style, const flags_option_spec_t *option);

static bool write_option_groups(const flags_schema_t *schema, FILE *output, const flags_help_style_t *style) {
  size_t width = style ? 0 : flags_help_option_width(schema);
  for (size_t i = 0; i < schema->option_count; ++i) {
    const char *group = option_group(&schema->options[i]);
    size_t first = 0;
    while (first < i && strcmp(group, option_group(&schema->options[first])))
      ++first;
    if (first != i)
      continue;
    if (style ? !flags_help_write_section(style, group) : fprintf(output, "%s\n", group) < 0)
      return false;
    for (size_t j = i; j < schema->option_count; ++j) {
      const flags_option_spec_t *option = &schema->options[j];
      if (strcmp(group, option_group(option)) != 0)
        continue;
      if (style ? !write_rich_option(style, option) : !write_help_option(option, width, output))
        return false;
    }
    if (fputc('\n', output) == EOF)
      return false;
  }
  return true;
}

bool flags_help_write_grouped_options(const flags_schema_t *schema, const char *program_name, const char *description, FILE *output) {
  return write_help_heading(schema, program_name, description, output) && write_option_groups(schema, output, NULL);
}

static bool help_style_valid(const flags_help_style_t *style) {
  return style && style->output && !ferror(style->output);
}

static const char *help_color(const flags_help_style_t *style, const char *code) {
  return style->color ? code : "";
}

static size_t help_word_width(const char *word, size_t length) {
  size_t width = 0;
  for (size_t offset = 0; offset < length;) {
#ifdef LIBFLAGS_HELP_HAS_UTF8PROC
    utf8proc_int32_t codepoint;
    utf8proc_ssize_t bytes = utf8proc_iterate((const utf8proc_uint8_t *)word + offset, (utf8proc_ssize_t)(length - offset), &codepoint);
    if (bytes > 0) {
      int cells = utf8proc_charwidth(codepoint);
      if (cells > 0)
        width += (size_t)cells;
      offset += (size_t)bytes;
      continue;
    }
#endif
    if (((unsigned char)word[offset] & 0xc0) != 0x80)
      ++width;
    ++offset;
  }
  return width;
}

static bool write_help_prose(const flags_help_style_t *style, const char *text, unsigned indent) {
  if (!text || !*text)
    return true;
  FILE *output = style->output;
  unsigned columns = style->columns ? style->columns : 80;
  size_t column = 0;
  while (*text) {
    if (*text == '\n') {
      fputc('\n', output);
      column = 0;
      ++text;
      continue;
    }
    size_t spaces = strspn(text, " \t");
    text += spaces;
    size_t length = strcspn(text, " \t\n");
    if (!length)
      continue;
    size_t width = help_word_width(text, length);
    if (column && column + 1 + width > columns) {
      fputc('\n', output);
      column = 0;
      spaces = 0;
    }
    if (column) {
      fputc(' ', output);
      ++column;
    } else {
      for (size_t i = 0; i < indent + spaces; ++i)
        fputc(' ', output);
      column = indent + spaces;
    }
    fwrite(text, 1, length, output);
    text += length;
    column += width;
  }
  if (column)
    fputc('\n', output);
  return !ferror(output);
}

bool flags_help_write_title(const flags_help_style_t *style, const char *title, const char *description) {
  if (!help_style_valid(style) || !title)
    return false;
  FILE *output = style->output;
  fprintf(output, "%s%s%s", help_color(style, "\033[1;35m"), title, help_color(style, "\033[0m"));
  if (description && *description)
    fprintf(output, " %s %s", style->utf8 ? "\xe2\x80\x94" : "-", description);
  return fputs("\n\n", output) != EOF && !ferror(output);
}

bool flags_help_write_section(const flags_help_style_t *style, const char *heading) {
  return help_style_valid(style) && heading && fprintf(style->output, "%s%s%s\n", help_color(style, "\033[1;36m"), heading, help_color(style, "\033[0m")) >= 0;
}

bool flags_help_write_entry(const flags_help_style_t *style, const char *label, const char *description) {
  if (!help_style_valid(style))
    return false;
  if (label && fprintf(style->output, "  %s%s%s\n", help_color(style, "\033[32m"), label, help_color(style, "\033[0m")) < 0)
    return false;
  return write_help_prose(style, description, label ? 4 : 2);
}

static bool write_rich_option(const flags_help_style_t *style, const flags_option_spec_t *option) {
  FILE *output = style->output;
  const char *reset = help_color(style, "\033[0m");
  fprintf(output, "  %s", help_color(style, "\033[33m"));
  if (option->short_name)
    fprintf(output, "-%c, ", option->short_name);
  fprintf(output, "--%s%s", option->name, reset);
  if (option->argument_requirement != FLAGS_ARGUMENT_NONE) {
    const char *metavar = option->metavar ? option->metavar : flags_type_placeholder(option->type);
    bool optional = option->argument_requirement == FLAGS_ARGUMENT_OPTIONAL;
    fprintf(output, "%s%s%s%s%s", optional ? "[=" : " ", help_color(style, "\033[32m"), metavar, reset, optional ? "]" : "");
  }
  if (option->required)
    fputs(" (required)", output);
  fputc('\n', output);
  const char *description = option->description;
  if (!write_help_prose(style, description, 4))
    return false;
  char value[128];
  const char *default_text = flags_help_default(option, value, sizeof(value));
  if (default_text && *default_text && (!description || (!strstr(description, "(default:") && !strstr(description, "=default)"))))
    fprintf(output, "    %s(default: %s)%s\n", help_color(style, "\033[2m"), default_text, reset);
  if (option->environment_name && *option->environment_name)
    fprintf(output, "    %s(env: %s)%s\n", help_color(style, "\033[2m"), option->environment_name, reset);
  return !ferror(output);
}

bool flags_help_write_schema(const flags_help_style_t *style, const flags_schema_t *schema) {
  return help_style_valid(style) && schema && (!schema->option_count || schema->options) && write_option_groups(schema, style->output, style);
}
