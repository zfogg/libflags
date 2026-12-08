/**
 * @file explicit.h
 * @brief Persistent snapshots of libflags option source metadata.
 */
#pragma once
#include <libflags/api.h>

#include <stdbool.h>

#include <libflags/flags.h>

/** Opaque snapshot of which options have explicit assignments. */
typedef struct flags_explicit_snapshot flags_explicit_snapshot_t;

/**
 * @brief Creates an explicitness snapshot from a flags context.
 * @param context Context whose option source metadata is copied.
 * @return Owned snapshot, or NULL on invalid input/allocation failure.
 */
FLAGS_API flags_explicit_snapshot_t *flags_explicit_snapshot_create(const flags_context_t *context);

/**
 * @brief Merges explicit assignments from a context into a snapshot.
 * @param snapshot Snapshot to update.
 * @param context Context whose explicitly assigned options are merged.
 * @return Whether the merge succeeded.
 */
FLAGS_API bool flags_explicit_snapshot_merge(flags_explicit_snapshot_t *snapshot, const flags_context_t *context);

/**
 * @brief Checks whether an option is explicitly assigned in a snapshot.
 * @param snapshot Snapshot to inspect.
 * @param name Canonical option name.
 * @return true when the option was explicitly assigned, otherwise false.
 */
FLAGS_API bool flags_explicit_snapshot_was_set(const flags_explicit_snapshot_t *snapshot, const char *name);

/**
 * @brief Destroys an explicitness snapshot.
 * @param snapshot Snapshot to release; NULL is allowed.
 */
FLAGS_API void flags_explicit_snapshot_destroy(flags_explicit_snapshot_t *snapshot);

/**
 * @brief Merges explicit assignments into libflags' process-wide option state.
 * @param context Context whose source metadata is merged.
 * @return true on success, or false when the context is invalid/allocation fails.
 * @note This state survives destruction of short-lived parse/configuration contexts.
 */
FLAGS_API bool flags_explicit_state_merge(const flags_context_t *context);

/**
 * @brief Checks libflags' process-wide explicit option state.
 * @param name Canonical option name.
 * @return true when the option was assigned by a non-default source.
 */
FLAGS_API bool flags_explicit_state_was_set(const char *name);

/**
 * @brief Updates the process-wide explicit state for a runtime assignment.
 * @param name Canonical option name.
 * @param explicitly_set Whether the option should be treated as explicit.
 * @return true when the state was updated, or false for invalid input or an
 *         unavailable option state.
 * @note This is intended for libraries that apply validated settings after
 *       command-line and configuration parsing has completed.
 */
FLAGS_API bool flags_explicit_state_set(const char *name, bool explicitly_set);

/** @brief Clears libflags' process-wide explicit option state. */
FLAGS_API void flags_explicit_state_destroy(void);
