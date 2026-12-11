#include "test_support.h"

#include <stdlib.h>
#include <string.h>

/* One-shot failure and call count for checking menu commits in isolation. */
static Result next_commit_failure = RESULT_OK;
static unsigned int commit_calls = 0;

void test_state_init(AppState *state)
{
    memset(state, 0, sizeof(*state));
    state->menu.next_option_id = 1;
    state->menu.revision = 1;
}

void menu_backend_dispose(MenuStore *store)
{
    if (store == NULL) {
        return;
    }
    if (store->options != NULL) {
        memset(store->options, 0,
               store->option_count * sizeof(*store->options));
        free(store->options);
    }
    memset(store, 0, sizeof(*store));
}

void test_state_dispose(AppState *state)
{
    if (state != NULL) {
        menu_backend_dispose(&state->menu);
    }
}

Result menu_backend_read(const AppState *state, const MenuStore **out_store)
{
    if (state == NULL || out_store == NULL) {
        return RESULT_INVALID_ARGUMENT;
    }
    *out_store = &state->menu;
    return RESULT_OK;
}

Result menu_backend_clone(const AppState *state, MenuStore *out_store)
{
    if (state == NULL || out_store == NULL) {
        return RESULT_INVALID_ARGUMENT;
    }
    memset(out_store, 0, sizeof(*out_store));
    out_store->next_option_id = state->menu.next_option_id;
    out_store->revision = state->menu.revision;
    if (state->menu.option_count != 0) {
        if (state->menu.option_count > SIZE_MAX / sizeof(*out_store->options)) {
            return RESULT_NO_MEMORY;
        }
        out_store->options =
            malloc(state->menu.option_count * sizeof(*out_store->options));
        if (out_store->options == NULL) {
            return RESULT_NO_MEMORY;
        }
        memcpy(out_store->options, state->menu.options,
               state->menu.option_count * sizeof(*out_store->options));
        out_store->option_capacity = state->menu.option_count;
    }
    out_store->option_count = state->menu.option_count;
    return RESULT_OK;
}

Result menu_backend_commit(AppState *state, MenuStore *candidate)
{
    MenuStore previous;

    ++commit_calls;
    if (state == NULL || candidate == NULL) {
        return RESULT_INVALID_ARGUMENT;
    }
    if (next_commit_failure != RESULT_OK) {
        Result failure = next_commit_failure;

        next_commit_failure = RESULT_OK;
        return failure;
    }
    previous = state->menu;
    state->menu = *candidate;
    memset(candidate, 0, sizeof(*candidate));
    menu_backend_dispose(&previous);
    return RESULT_OK;
}

Result test_state_append(AppState *state, MenuOptionId option_id,
                         MenuCategory category, const char *name,
                         Money price_cents, bool available)
{
    MenuOption *options;
    MenuOption *record;
    size_t new_capacity;
    size_t length;

    if (state->menu.option_count == state->menu.option_capacity) {
        new_capacity = state->menu.option_capacity == 0
                           ? 8
                           : state->menu.option_capacity * 2;
        if (new_capacity > SIZE_MAX / sizeof(*options)) {
            return RESULT_NO_MEMORY;
        }
        options = realloc(state->menu.options, new_capacity * sizeof(*options));
        if (options == NULL) {
            return RESULT_NO_MEMORY;
        }
        state->menu.options = options;
        state->menu.option_capacity = new_capacity;
    }
    record = &state->menu.options[state->menu.option_count];
    memset(record, 0, sizeof(*record));
    record->option_id = option_id;
    record->category = category;
    record->price_cents = price_cents;
    record->available = available;
    if (name != NULL) {
        length = strlen(name);
        if (length >= sizeof(record->name)) {
            return RESULT_INVALID_INPUT;
        }
        memcpy(record->name, name, length + 1);
    }
    ++state->menu.option_count;
    return RESULT_OK;
}

void test_state_set_counters(AppState *state, MenuOptionId next_option_id,
                             uint64_t revision)
{
    state->menu.next_option_id = next_option_id;
    state->menu.revision = revision;
}

void test_state_fail_next_commit(Result failure)
{
    next_commit_failure = failure;
}

unsigned int test_state_commit_calls(void)
{
    return commit_calls;
}
