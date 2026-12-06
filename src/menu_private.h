#ifndef PIZZA_MENU_PRIVATE_H
#define PIZZA_MENU_PRIVATE_H

#include <stddef.h>

#include "models.h"
#include "result.h"

/* Shared only by menu.c, pricing.c's dependencies and the storage
 * implementation. AppState stays opaque to the public modules: storage owns
 * this menu portion inside its own state object and supplies the four backend
 * operations below, following the same seam style as account_private.h.
 *
 * Every successful menu write must be durable before the public function
 * returns, so menu_backend_commit must persist the whole state (menu and every
 * other portion stored by member 5) and publish the candidate in memory. */
typedef struct {
    MenuOption *options;
    size_t option_count;
    size_t option_capacity;
    MenuOptionId next_option_id;
    uint64_t revision;
} MenuStore;

/* Borrowed, read-only store. The caller must not modify it, free it or keep it
 * across another menu call. */
Result menu_backend_read(const AppState *state, const MenuStore **out_store);

/* Deep clone of the menu portion. The caller owns the clone and releases it
 * with menu_backend_dispose. On failure the clone must be empty and safe to
 * dispose. */
Result menu_backend_clone(const AppState *state, MenuStore *out_store);

/* Atomically persist and publish candidate. On success storage takes ownership
 * of the option array and clears candidate. On failure candidate remains owned
 * by the caller, the previous in-memory state and the previous data file both
 * stay intact, and a storage or write error (normally RESULT_IO_ERROR) is
 * returned. */
Result menu_backend_commit(AppState *state, MenuStore *candidate);

/* Release a candidate/clone, wiping option records before freeing them. NULL and
 * an already-empty store are allowed. */
void menu_backend_dispose(MenuStore *store);

#endif
