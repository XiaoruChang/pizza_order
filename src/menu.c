#include "menu.h"

#include "menu_private.h"

#include <stdlib.h>
#include <string.h>

/* A menu name follows the shared fixed-string rules: non-empty, fewer than
 * PIZZA_NAME_CAPACITY bytes including the terminating NUL, and free of ASCII
 * control characters. UTF-8 bytes count as bytes, never as characters. */
static bool valid_name(const char *name)
{
    size_t length = 0;
    size_t i;

    if (name == NULL) {
        return false;
    }
    while (length < PIZZA_NAME_CAPACITY && name[length] != '\0') {
        ++length;
    }
    if (length == 0 || length >= PIZZA_NAME_CAPACITY) {
        return false;
    }
    for (i = 0; i < length; ++i) {
        unsigned char byte = (unsigned char)name[i];

        if (byte < 0x20u || byte == 0x7fu) {
            return false;
        }
    }
    return true;
}

static bool valid_category(MenuCategory category)
{
    return category == MENU_CRUST || category == MENU_SIZE ||
           category == MENU_TOPPING;
}

/* A session only reaches these checks through the login interfaces; adapters
 * must not manufacture a manager role, and a manager always has account_id 0. */
static Result require_manager(const Session *manager)
{
    if (manager == NULL) {
        return RESULT_INVALID_ARGUMENT;
    }
    if (manager->role != SESSION_MANAGER || manager->account_id != 0) {
        return RESULT_PERMISSION_DENIED;
    }
    return RESULT_OK;
}

static Result read_store(const AppState *state, const MenuStore **out_store)
{
    Result result;

    if (state == NULL || out_store == NULL) {
        return RESULT_INVALID_ARGUMENT;
    }
    result = menu_backend_read(state, out_store);
    if (result == RESULT_OK && *out_store == NULL) {
        return RESULT_INVALID_DATA;
    }
    return result;
}

static Result clone_store(const AppState *state, MenuStore *out_store)
{
    Result result;

    if (state == NULL || out_store == NULL) {
        return RESULT_INVALID_ARGUMENT;
    }
    memset(out_store, 0, sizeof(*out_store));
    result = menu_backend_clone(state, out_store);
    if (result != RESULT_OK) {
        menu_backend_dispose(out_store);
    }
    return result;
}

/* Internal invariants that storage_validate also enforces. A corrupt store must
 * never be silently repaired or overwritten by a business write. */
static Result check_store(const MenuStore *store)
{
    if (store->revision == 0 || store->next_option_id == 0) {
        return RESULT_INVALID_DATA;
    }
    if (store->option_count > store->option_capacity) {
        return RESULT_INVALID_DATA;
    }
    if (store->option_count != 0 && store->options == NULL) {
        return RESULT_INVALID_DATA;
    }
    return RESULT_OK;
}

/* Every successful menu write increases the persistent menu revision. An
 * exhausted revision fails the whole operation without changing anything. */
static Result check_revision_room(const MenuStore *store)
{
    return store->revision == UINT64_MAX ? RESULT_OVERFLOW : RESULT_OK;
}

static Result reserve_option(MenuStore *store)
{
    size_t new_capacity;
    MenuOption *options;

    if (store->option_count < store->option_capacity) {
        return RESULT_OK;
    }
    if (store->option_capacity == 0) {
        new_capacity = 8;
    } else {
        if (store->option_capacity > SIZE_MAX / 2) {
            return RESULT_NO_MEMORY;
        }
        new_capacity = store->option_capacity * 2;
    }
    if (new_capacity > SIZE_MAX / sizeof(*options)) {
        return RESULT_NO_MEMORY;
    }
    options = realloc(store->options, new_capacity * sizeof(*options));
    if (options == NULL) {
        return RESULT_NO_MEMORY;
    }
    store->options = options;
    store->option_capacity = new_capacity;
    return RESULT_OK;
}

static MenuOption *find_option(MenuStore *store, MenuOptionId option_id)
{
    size_t i;

    for (i = 0; i < store->option_count; ++i) {
        if (store->options[i].option_id == option_id) {
            return &store->options[i];
        }
    }
    return NULL;
}

static const MenuOption *find_option_const(const MenuStore *store,
                                           MenuOptionId option_id)
{
    size_t i;

    for (i = 0; i < store->option_count; ++i) {
        if (store->options[i].option_id == option_id) {
            return &store->options[i];
        }
    }
    return NULL;
}

Result menu_get(const AppState *state, MenuOptionId option_id,
                MenuOption *out_option)
{
    const MenuStore *store;
    const MenuOption *option;
    Result result;

    if (state == NULL || out_option == NULL) {
        return RESULT_INVALID_ARGUMENT;
    }
    if (option_id == 0) {
        return RESULT_INVALID_INPUT;
    }
    result = read_store(state, &store);
    if (result != RESULT_OK) {
        return result;
    }
    option = find_option_const(store, option_id);
    if (option == NULL) {
        return RESULT_NOT_FOUND;
    }
    *out_option = *option;
    return RESULT_OK;
}

Result menu_list(const AppState *state, MenuCategory category,
                 bool include_unavailable, MenuOption *out_options,
                 size_t capacity, size_t *out_count)
{
    const MenuStore *store;
    size_t required = 0;
    size_t written = 0;
    size_t i;
    Result result;

    if (state == NULL || out_count == NULL) {
        return RESULT_INVALID_ARGUMENT;
    }
    if (!valid_category(category)) {
        return RESULT_INVALID_INPUT;
    }
    if (out_options == NULL && capacity != 0) {
        return RESULT_INVALID_ARGUMENT;
    }
    result = read_store(state, &store);
    if (result != RESULT_OK) {
        return result;
    }
    for (i = 0; i < store->option_count; ++i) {
        const MenuOption *option = &store->options[i];

        if (option->category != category) {
            continue;
        }
        if (!include_unavailable && !option->available) {
            continue;
        }
        ++required;
    }
    if (out_options == NULL) {
        *out_count = required;
        return RESULT_OK;
    }
    if (capacity < required) {
        *out_count = required;
        return RESULT_BUFFER_TOO_SMALL;
    }
    /* Records are copied in ascending option_id order without assuming the
     * stored array order, so the public list contract holds even after future
     * loading or maintenance code reorders the private collection. */
    for (i = 0; i < store->option_count; ++i) {
        const MenuOption *option = &store->options[i];
        size_t position;

        if (option->category != category) {
            continue;
        }
        if (!include_unavailable && !option->available) {
            continue;
        }
        position = written;
        while (position > 0 &&
               out_options[position - 1].option_id > option->option_id) {
            out_options[position] = out_options[position - 1];
            --position;
        }
        out_options[position] = *option;
        ++written;
    }
    *out_count = written;
    return RESULT_OK;
}

Result menu_get_revision(const AppState *state, uint64_t *out_revision)
{
    const MenuStore *store;
    Result result;

    if (state == NULL || out_revision == NULL) {
        return RESULT_INVALID_ARGUMENT;
    }
    result = read_store(state, &store);
    if (result != RESULT_OK) {
        return result;
    }
    if (store->revision == 0) {
        return RESULT_INVALID_DATA;
    }
    *out_revision = store->revision;
    return RESULT_OK;
}

Result menu_add(AppState *state, const Session *manager,
                const MenuOptionCreate *option, MenuOptionId *out_option_id)
{
    MenuStore candidate;
    MenuOptionId assigned_id;
    MenuOption *record;
    size_t name_length;
    Result result;

    if (state == NULL || manager == NULL || option == NULL ||
        out_option_id == NULL) {
        return RESULT_INVALID_ARGUMENT;
    }
    result = require_manager(manager);
    if (result != RESULT_OK) {
        return result;
    }
    if (!valid_category(option->category)) {
        return RESULT_INVALID_INPUT;
    }
    if (!valid_name(option->name) || option->price_cents < 0) {
        return RESULT_INVALID_INPUT;
    }
    result = clone_store(state, &candidate);
    if (result != RESULT_OK) {
        return result;
    }
    result = check_store(&candidate);
    if (result == RESULT_OK) {
        result = check_revision_room(&candidate);
    }
    if (result == RESULT_OK && candidate.next_option_id == UINT64_MAX) {
        result = RESULT_OVERFLOW;
    }
    if (result == RESULT_OK) {
        result = reserve_option(&candidate);
    }
    if (result == RESULT_OK) {
        assigned_id = candidate.next_option_id;
        record = &candidate.options[candidate.option_count];
        memset(record, 0, sizeof(*record));
        record->option_id = assigned_id;
        record->category = option->category;
        name_length = strlen(option->name);
        memcpy(record->name, option->name, name_length + 1);
        record->price_cents = option->price_cents;
        record->available = true;
        ++candidate.option_count;
        ++candidate.next_option_id;
        ++candidate.revision;
        result = menu_backend_commit(state, &candidate);
    }
    if (result != RESULT_OK) {
        menu_backend_dispose(&candidate);
        return result;
    }
    *out_option_id = assigned_id;
    return RESULT_OK;
}

Result menu_update(AppState *state, const Session *manager,
                   MenuOptionId option_id, const MenuOptionUpdate *update)
{
    MenuStore candidate;
    MenuOption *record = NULL;
    size_t name_length;
    Result result;

    if (state == NULL || manager == NULL || update == NULL) {
        return RESULT_INVALID_ARGUMENT;
    }
    result = require_manager(manager);
    if (result != RESULT_OK) {
        return result;
    }
    if (option_id == 0) {
        return RESULT_INVALID_INPUT;
    }
    if (!valid_name(update->name) || update->price_cents < 0) {
        return RESULT_INVALID_INPUT;
    }
    result = clone_store(state, &candidate);
    if (result != RESULT_OK) {
        return result;
    }
    result = check_store(&candidate);
    if (result == RESULT_OK) {
        record = find_option(&candidate, option_id);
        if (record == NULL) {
            result = RESULT_NOT_FOUND;
        }
    }
    if (result == RESULT_OK) {
        result = check_revision_room(&candidate);
    }
    if (result == RESULT_OK) {
        name_length = strlen(update->name);
        memset(record->name, 0, sizeof(record->name));
        memcpy(record->name, update->name, name_length + 1);
        record->price_cents = update->price_cents;
        ++candidate.revision;
        result = menu_backend_commit(state, &candidate);
    }
    if (result != RESULT_OK) {
        menu_backend_dispose(&candidate);
    }
    return result;
}

Result menu_set_available(AppState *state, const Session *manager,
                          MenuOptionId option_id, bool available)
{
    MenuStore candidate;
    MenuOption *record = NULL;
    Result result;

    if (state == NULL || manager == NULL) {
        return RESULT_INVALID_ARGUMENT;
    }
    result = require_manager(manager);
    if (result != RESULT_OK) {
        return result;
    }
    if (option_id == 0) {
        return RESULT_INVALID_INPUT;
    }
    result = clone_store(state, &candidate);
    if (result != RESULT_OK) {
        return result;
    }
    result = check_store(&candidate);
    if (result == RESULT_OK) {
        record = find_option(&candidate, option_id);
        if (record == NULL) {
            result = RESULT_NOT_FOUND;
        }
    }
    if (result == RESULT_OK) {
        result = check_revision_room(&candidate);
    }
    if (result == RESULT_OK) {
        /* Both directions are successful writes, even when the value already
         * matches, so the revision still advances. */
        record->available = available;
        ++candidate.revision;
        result = menu_backend_commit(state, &candidate);
    }
    if (result != RESULT_OK) {
        menu_backend_dispose(&candidate);
    }
    return result;
}
