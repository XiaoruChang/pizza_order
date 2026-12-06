#ifndef PIZZA_TEST_MENU_SUPPORT_H
#define PIZZA_TEST_MENU_SUPPORT_H

#include <stdbool.h>
#include <stddef.h>

#include "menu_private.h"
#include "models.h"
#include "result.h"

/* Test-only state and backend. Production storage owns AppState and implements
 * the same four menu_backend_* operations; no production layout is defined
 * here and this header is never installed or linked into the application. */
struct AppState {
    MenuStore menu;
};

void test_state_init(AppState *state);
void test_state_dispose(AppState *state);

/* Append a record directly, bypassing the manager checks, so tests can build
 * unsorted or deliberately inconsistent collections. Counters are untouched. */
Result test_state_append(AppState *state, MenuOptionId option_id,
                         MenuCategory category, const char *name,
                         Money price_cents, bool available);

void test_state_set_counters(AppState *state, MenuOptionId next_option_id,
                             uint64_t revision);

/* Make the next menu_backend_commit return failure once. RESULT_OK clears it. */
void test_state_fail_next_commit(Result failure);
unsigned int test_state_commit_calls(void);

#endif
