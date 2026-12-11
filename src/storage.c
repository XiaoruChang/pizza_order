#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "state_private.h"
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#else
#include <unistd.h>
#include <sys/stat.h>
#endif

static bool text_valid(const char *text, size_t capacity)
{
    size_t i;
    if (text[0] == 0) return false;
    for (i = 0; i < capacity; ++i) {
        unsigned char ch = (unsigned char)text[i];
        if (ch == 0) return true;
        if (ch < 32 || ch == 127) return false;
    }
    return false;
}

AccountRecord *state_find_customer(AppState *state, AccountId id)
{
    size_t i;
    for (i = 0; i < state->accounts.customer_count; ++i)
        if (state->accounts.customers[i].account_id == id) return &state->accounts.customers[i];
    return NULL;
}

Result state_require_customer(const AppState *state, const Session *session)
{
    size_t i;
    if (state == NULL || session == NULL) return RESULT_INVALID_ARGUMENT;
    if (session->role != SESSION_CUSTOMER || session->account_id == 0) return RESULT_PERMISSION_DENIED;
    for (i = 0; i < state->accounts.customer_count; ++i) {
        const AccountRecord *record = &state->accounts.customers[i];
        if (record->account_id == session->account_id)
            return record->active ? RESULT_OK : RESULT_ACCOUNT_INACTIVE;
    }
    return RESULT_NOT_FOUND;
}

Result state_require_manager(const Session *session)
{
    if (session == NULL) return RESULT_INVALID_ARGUMENT;
    return session->role == SESSION_MANAGER && session->account_id == 0
               ? RESULT_OK : RESULT_PERMISSION_DENIED;
}

static const MenuOption *option_by_id(const AppState *state, MenuOptionId id)
{
    size_t i;
    for (i = 0; i < state->menu.option_count; ++i)
        if (state->menu.options[i].option_id == id) return &state->menu.options[i];
    return NULL;
}

Result storage_validate(const AppState *state)
{
    size_t i, j, k;
    const AccountStore *a;
    const MenuStore *m;
    if (state == NULL) return RESULT_INVALID_ARGUMENT;
    a = &state->accounts; m = &state->menu;
    if (!a->manager_configured || !text_valid(a->manager_username, sizeof(a->manager_username)) ||
        a->manager_credential.iterations != CREDENTIAL_ITERATIONS || a->next_account_id == 0 ||
        m->next_option_id == 0 || m->revision == 0 || state->next_order_id == 0 ||
        a->customer_count > a->customer_capacity || m->option_count > m->option_capacity ||
        state->order_count > state->order_capacity ||
        (a->customer_count != 0 && a->customers == NULL) ||
        (m->option_count != 0 && m->options == NULL) ||
        (state->order_count != 0 && state->orders == NULL)) return RESULT_INVALID_DATA;
    for (i = 0; i < a->customer_count; ++i) {
        const AccountRecord *c = &a->customers[i];
        if (c->account_id == 0 || c->account_id >= a->next_account_id || c->balance_cents < 0 ||
            !text_valid(c->profile.name, sizeof(c->profile.name)) ||
            !text_valid(c->profile.telephone, sizeof(c->profile.telephone)) ||
            c->credential.iterations != CREDENTIAL_ITERATIONS) return RESULT_INVALID_DATA;
        for (j = 0; j < i; ++j) if (a->customers[j].account_id == c->account_id) return RESULT_INVALID_DATA;
    }
    for (i = 0; i < m->option_count; ++i) {
        const MenuOption *o = &m->options[i];
        if (o->option_id == 0 || o->option_id >= m->next_option_id ||
            o->category < MENU_CRUST || o->category > MENU_TOPPING || o->price_cents < 0 ||
            !text_valid(o->name, sizeof(o->name))) return RESULT_INVALID_DATA;
        for (j = 0; j < i; ++j) if (m->options[j].option_id == o->option_id) return RESULT_INVALID_DATA;
    }
    for (i = 0; i < state->order_count; ++i) {
        const Order *o = &state->orders[i];
        bool customer_found = false;
        Money total = 0;
        if (o->order_id == 0 || o->order_id >= state->next_order_id || o->created_at_utc < 0 ||
            o->status != ORDER_PAID || o->line_count == 0 || o->line_count > PIZZA_MAX_ORDER_LINES)
            return RESULT_INVALID_DATA;
        for (j = 0; j < a->customer_count; ++j)
            if (a->customers[j].account_id == o->customer_id) customer_found = true;
        if (!customer_found) return RESULT_INVALID_DATA;
        for (j = 0; j < i; ++j) if (state->orders[j].order_id == o->order_id) return RESULT_INVALID_DATA;
        for (j = 0; j < o->line_count; ++j) {
            const OrderLine *line = &o->lines[j];
            const MenuOptionId ids[3] = {line->config.crust_id, line->config.size_id, line->config.topping_id};
            for (k = 0; k < 3; ++k) {
                const MenuOption *option = option_by_id(state, ids[k]);
                if (option == NULL || option->category != (MenuCategory)(k + 1)) return RESULT_INVALID_DATA;
            }
            if (!text_valid(line->crust_name, sizeof(line->crust_name)) ||
                !text_valid(line->size_name, sizeof(line->size_name)) ||
                !text_valid(line->topping_name, sizeof(line->topping_name)) ||
                line->quantity == 0 || line->quantity > PIZZA_MAX_LINE_QUANTITY || line->unit_price_cents < 0 ||
                line->unit_price_cents > INT64_MAX / line->quantity ||
                line->subtotal_cents != line->unit_price_cents * line->quantity ||
                total > INT64_MAX - line->subtotal_cents) return RESULT_INVALID_DATA;
            total += line->subtotal_cents;
        }
        if (o->total_cents != total) return RESULT_INVALID_DATA;
    }
    return RESULT_OK;
}

void account_backend_dispose(AccountStore *store)
{
    if (store == NULL) return;
    if (store->customers != NULL) {
        credential_wipe(store->customers, store->customer_capacity * sizeof(*store->customers));
        free(store->customers);
    }
    credential_wipe(store, sizeof(*store));
}

void menu_backend_dispose(MenuStore *store)
{
    if (store == NULL) return;
    free(store->options);
    memset(store, 0, sizeof(*store));
}

void storage_close(AppState *state)
{
    if (state == NULL) return;
    account_backend_dispose(&state->accounts);
    menu_backend_dispose(&state->menu);
    free(state->orders); free(state->data_path);
    credential_wipe(state, sizeof(*state)); free(state);
}

Result account_backend_read(const AppState *state, const AccountStore **out)
{
    if (state == NULL || out == NULL) return RESULT_INVALID_ARGUMENT;
    *out = &state->accounts; return RESULT_OK;
}
Result menu_backend_read(const AppState *state, const MenuStore **out)
{
    if (state == NULL || out == NULL) return RESULT_INVALID_ARGUMENT;
    *out = &state->menu; return RESULT_OK;
}
Result account_backend_clone(const AppState *state, AccountStore *out)
{
    if (state == NULL || out == NULL) return RESULT_INVALID_ARGUMENT;
    *out = state->accounts; out->customers = NULL;
    out->customer_capacity = out->customer_count;
    if (out->customer_count != 0) {
        if (out->customer_count > SIZE_MAX / sizeof(*out->customers)) { memset(out, 0, sizeof(*out)); return RESULT_NO_MEMORY; }
        out->customers = malloc(out->customer_count * sizeof(*out->customers));
        if (out->customers == NULL) { memset(out, 0, sizeof(*out)); return RESULT_NO_MEMORY; }
        memcpy(out->customers, state->accounts.customers, out->customer_count * sizeof(*out->customers));
    }
    return RESULT_OK;
}
Result menu_backend_clone(const AppState *state, MenuStore *out)
{
    if (state == NULL || out == NULL) return RESULT_INVALID_ARGUMENT;
    *out = state->menu; out->options = NULL; out->option_capacity = out->option_count;
    if (out->option_count != 0) {
        if (out->option_count > SIZE_MAX / sizeof(*out->options)) { memset(out, 0, sizeof(*out)); return RESULT_NO_MEMORY; }
        out->options = malloc(out->option_count * sizeof(*out->options));
        if (out->options == NULL) { memset(out, 0, sizeof(*out)); return RESULT_NO_MEMORY; }
        memcpy(out->options, state->menu.options, out->option_count * sizeof(*out->options));
    }
    return RESULT_OK;
}
Result state_clone(const AppState *state, AppState **out)
{
    AppState *copy;
    Result result;
    if (state == NULL || out == NULL || *out != NULL) return RESULT_INVALID_ARGUMENT;
    copy = calloc(1, sizeof(*copy));
    if (copy == NULL) return RESULT_NO_MEMORY;
    result = account_backend_clone(state, &copy->accounts);
    if (result == RESULT_OK) result = menu_backend_clone(state, &copy->menu);
    if (result == RESULT_OK && state->order_count != 0) {
        if (state->order_count > SIZE_MAX / sizeof(*copy->orders)) result = RESULT_NO_MEMORY;
        else {
            copy->orders = malloc(state->order_count * sizeof(*copy->orders));
            if (copy->orders == NULL) result = RESULT_NO_MEMORY;
            else memcpy(copy->orders, state->orders, state->order_count * sizeof(*copy->orders));
        }
    }
    if (result != RESULT_OK) { storage_close(copy); return result; }
    copy->order_count = state->order_count; copy->order_capacity = state->order_count;
    copy->next_order_id = state->next_order_id;
    *out = copy; return RESULT_OK;
}

/* Explicit little-endian fields; no ABI-dependent struct images on disk. */
typedef struct { FILE *file; bool reading; bool ok; Result error; } Codec;
static void bytes(Codec *codec, void *data, size_t size)
{
    if (!codec->ok) return;
    codec->ok = (codec->reading ? fread(data, 1, size, codec->file) : fwrite(data, 1, size, codec->file)) == size;
}
static void number(Codec *codec, uint64_t *value)
{
    unsigned char encoded[8];
    size_t i;
    if (!codec->reading) for (i = 0; i < 8; ++i) encoded[i] = (unsigned char)(*value >> (8 * i));
    bytes(codec, encoded, sizeof(encoded));
    if (codec->reading && codec->ok) {
        *value = 0;
        for (i = 0; i < 8; ++i) *value |= (uint64_t)encoded[i] << (8 * i);
    }
}
static void money(Codec *codec, Money *value)
{
    uint64_t raw = codec->reading ? 0 : (uint64_t)*value;
    number(codec, &raw);
    if (raw > INT64_MAX) codec->ok = false;
    if (codec->reading && codec->ok) *value = (Money)raw;
}
static void codec_boolean(Codec *codec, bool *value)
{
    uint64_t raw = codec->reading ? 0 : (*value ? 1u : 0u);
    number(codec, &raw);
    if (raw > 1) codec->ok = false;
    if (codec->reading && codec->ok) *value = raw != 0;
}
static void credential(Codec *codec, Credential *value)
{
    uint64_t rounds = codec->reading ? 0 : value->iterations;
    number(codec, &rounds);
    if (rounds != CREDENTIAL_ITERATIONS) codec->ok = false;
    if (codec->reading) value->iterations = (uint32_t)rounds;
    bytes(codec, value->salt, sizeof(value->salt)); bytes(codec, value->digest, sizeof(value->digest));
}
static void *allocate_records(Codec *codec, void *current, size_t *count, size_t size)
{
    uint64_t raw = codec->reading ? 0 : (uint64_t)*count;
    number(codec, &raw);
    if (!codec->ok || raw > SIZE_MAX / size) { codec->ok = false; return current; }
    if (codec->reading) {
        /* Each record consumes at least its count in bytes; reject bogus huge
         * counts before allocation, even on a truncated or hostile file. */
        long position = ftell(codec->file), end;
        if (position < 0 || fseek(codec->file, 0, SEEK_END) != 0) {
            codec->ok = false; codec->error = RESULT_IO_ERROR; return current;
        }
        end = ftell(codec->file);
        if (fseek(codec->file, position, SEEK_SET) != 0 || end < position || raw > (uint64_t)(end - position) / 8) {
            codec->ok = false; return current;
        }
        *count = (size_t)raw;
        current = raw == 0 ? NULL : calloc((size_t)raw, size);
        if (raw != 0 && current == NULL) { codec->ok = false; codec->error = RESULT_NO_MEMORY; }
    }
    return current;
}
static void encode_state(Codec *codec, AppState *state)
{
    char magic[8] = {'P','I','Z','Z','A','0','1','\n'};
    const char expected[8] = {'P','I','Z','Z','A','0','1','\n'};
    uint64_t version = PIZZA_STORAGE_FORMAT_VERSION;
    size_t i, j;
    bytes(codec, magic, sizeof(magic)); number(codec, &version);
    if (memcmp(magic, expected, sizeof(magic)) != 0 || version != PIZZA_STORAGE_FORMAT_VERSION) codec->ok = false;
    number(codec, &state->accounts.next_account_id); number(codec, &state->menu.next_option_id);
    number(codec, &state->menu.revision); number(codec, &state->next_order_id);
    bytes(codec, state->accounts.manager_username, sizeof(state->accounts.manager_username));
    credential(codec, &state->accounts.manager_credential);
    state->accounts.manager_configured = true;
    state->accounts.customers = allocate_records(codec, state->accounts.customers, &state->accounts.customer_count, sizeof(AccountRecord));
    if (!codec->ok) return;
    if (codec->reading) state->accounts.customer_capacity = state->accounts.customer_count;
    for (i = 0; i < state->accounts.customer_count && codec->ok; ++i) {
        AccountRecord *c = &state->accounts.customers[i];
        number(codec, &c->account_id);
        bytes(codec, c->profile.name, sizeof(c->profile.name));
        bytes(codec, c->profile.telephone, sizeof(c->profile.telephone));
        money(codec, &c->balance_cents); codec_boolean(codec, &c->active); credential(codec, &c->credential);
    }
    state->menu.options = allocate_records(codec, state->menu.options, &state->menu.option_count, sizeof(MenuOption));
    if (!codec->ok) return;
    if (codec->reading) state->menu.option_capacity = state->menu.option_count;
    for (i = 0; i < state->menu.option_count && codec->ok; ++i) {
        MenuOption *o = &state->menu.options[i];
        uint64_t category = codec->reading ? 0 : (uint64_t)o->category;
        number(codec, &o->option_id); number(codec, &category);
        if (category < MENU_CRUST || category > MENU_TOPPING) codec->ok = false;
        if (codec->reading) o->category = (MenuCategory)category;
        bytes(codec, o->name, sizeof(o->name)); money(codec, &o->price_cents); codec_boolean(codec, &o->available);
    }
    state->orders = allocate_records(codec, state->orders, &state->order_count, sizeof(Order));
    if (!codec->ok) return;
    if (codec->reading) state->order_capacity = state->order_count;
    for (i = 0; i < state->order_count && codec->ok; ++i) {
        Order *o = &state->orders[i];
        uint64_t status = codec->reading ? 0 : (uint64_t)o->status;
        uint64_t count = codec->reading ? 0 : (uint64_t)o->line_count;
        number(codec, &o->order_id); number(codec, &o->customer_id); money(codec, &o->created_at_utc);
        number(codec, &status); number(codec, &count);
        if (status != ORDER_PAID || count == 0 || count > PIZZA_MAX_ORDER_LINES) { codec->ok = false; return; }
        if (codec->reading) { o->status = (OrderStatus)status; o->line_count = (size_t)count; }
        money(codec, &o->total_cents);
        for (j = 0; j < o->line_count && codec->ok; ++j) {
            OrderLine *l = &o->lines[j];
            uint64_t quantity = codec->reading ? 0 : l->quantity;
            number(codec, &l->config.crust_id); number(codec, &l->config.size_id); number(codec, &l->config.topping_id);
            bytes(codec, l->crust_name, sizeof(l->crust_name)); bytes(codec, l->size_name, sizeof(l->size_name));
            bytes(codec, l->topping_name, sizeof(l->topping_name)); number(codec, &quantity);
            if (quantity == 0 || quantity > PIZZA_MAX_LINE_QUANTITY) codec->ok = false;
            if (codec->reading) l->quantity = (uint32_t)quantity;
            money(codec, &l->unit_price_cents); money(codec, &l->subtotal_cents);
        }
    }
}

/* Write a sibling temporary file and publish it after a successful flush and close. */
static Result persist(AppState *state, const char *path, bool create, AppState *faults)
{
    size_t length = strlen(path);
    char *temporary;
    FILE *file = NULL;
    bool ok;
    Codec codec;
    if (length > SIZE_MAX - 80) return RESULT_NO_MEMORY;
    temporary = malloc(length + 80);
    if (temporary == NULL) return RESULT_NO_MEMORY;
#ifdef _WIN32
    {
        static unsigned long sequence;
        unsigned int attempt;
        HANDLE handle = INVALID_HANDLE_VALUE;
        int descriptor;
        for (attempt = 0; attempt < 100; ++attempt) {
            snprintf(temporary, length + 80, "%s.tmp.%lu.%lu", path, (unsigned long)GetCurrentProcessId(), ++sequence);
            handle = CreateFileA(temporary, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
            if (handle != INVALID_HANDLE_VALUE || GetLastError() != ERROR_FILE_EXISTS) break;
        }
        if (handle != INVALID_HANDLE_VALUE) {
            descriptor = _open_osfhandle((intptr_t)handle, _O_BINARY);
            if (descriptor >= 0) {
                file = _fdopen(descriptor, "wb");
                if (file == NULL) { _close(descriptor); remove(temporary); }
            } else { CloseHandle(handle); remove(temporary); }
        }
    }
#else
    {
        int descriptor;
        snprintf(temporary, length + 80, "%s.tmp.XXXXXX", path);
        descriptor = mkstemp(temporary);
        if (descriptor >= 0) {
            file = fdopen(descriptor, "wb");
            if (file == NULL) { close(descriptor); remove(temporary); }
        }
    }
#endif
    if (file == NULL) { free(temporary); return RESULT_IO_ERROR; }
    codec.file = file; codec.reading = false; codec.ok = true; codec.error = RESULT_OK;
    encode_state(&codec, state);
    ok = codec.ok;
    if (faults != NULL && faults->fail_next_write != 0) { faults->fail_next_write = 0; ok = false; }
    if (fflush(file) != 0) ok = false;
#ifdef _WIN32
    if (_commit(_fileno(file)) != 0) ok = false;
#else
    if (fsync(fileno(file)) != 0) ok = false;
#endif
    if (fclose(file) != 0) ok = false;
    if (faults != NULL && faults->fail_next_replace != 0) { faults->fail_next_replace = 0; ok = false; }
    if (ok) {
#ifdef _WIN32
        ok = MoveFileExA(temporary, path, MOVEFILE_WRITE_THROUGH | (create ? 0 : MOVEFILE_REPLACE_EXISTING)) != 0;
        if (!ok && create && (GetLastError() == ERROR_ALREADY_EXISTS || GetLastError() == ERROR_FILE_EXISTS)) {
            remove(temporary); free(temporary); return RESULT_ALREADY_EXISTS;
        }
#else
        if (create) {
            ok = link(temporary, path) == 0;
            if (!ok && errno == EEXIST) { remove(temporary); free(temporary); return RESULT_ALREADY_EXISTS; }
        } else ok = rename(temporary, path) == 0;
#endif
    }
    remove(temporary); free(temporary);
    return ok ? RESULT_OK : RESULT_IO_ERROR;
}

Result state_commit(AppState *state, AppState *candidate)
{
    Result result;
    AppState old;
    if (state == NULL || candidate == NULL || state->data_path == NULL) return RESULT_INVALID_ARGUMENT;
    result = storage_validate(candidate);
    if (result == RESULT_OK) result = persist(candidate, state->data_path, false, state);
    if (result != RESULT_OK) return result;
    /* Transfer ownership after persistence succeeds, then free the old records. */
    old = *state;
    *state = *candidate; state->data_path = old.data_path;
    candidate->accounts = old.accounts; candidate->menu = old.menu; candidate->orders = old.orders;
    candidate->data_path = NULL;
    storage_close(candidate);
    return RESULT_OK;
}

Result account_backend_commit(AppState *state, AccountStore *candidate)
{
    AppState view;
    AccountStore old;
    Result result;
    if (state == NULL || candidate == NULL) return RESULT_INVALID_ARGUMENT;
    /* Validate and save the full shop with the candidate account records. */
    view = *state; view.accounts = *candidate;
    result = storage_validate(&view);
    if (result == RESULT_OK) result = persist(&view, state->data_path, false, state);
    if (result != RESULT_OK) return result;
    old = state->accounts; state->accounts = *candidate; memset(candidate, 0, sizeof(*candidate));
    account_backend_dispose(&old); return RESULT_OK;
}
Result menu_backend_commit(AppState *state, MenuStore *candidate)
{
    AppState view;
    MenuStore old;
    Result result;
    if (state == NULL || candidate == NULL) return RESULT_INVALID_ARGUMENT;
    view = *state; view.menu = *candidate;
    result = storage_validate(&view);
    if (result == RESULT_OK) result = persist(&view, state->data_path, false, state);
    if (result != RESULT_OK) return result;
    old = state->menu; state->menu = *candidate; memset(candidate, 0, sizeof(*candidate));
    menu_backend_dispose(&old); return RESULT_OK;
}

static bool config_valid(const StorageConfig *config, AppState **out)
{
    return config != NULL && config->data_path != NULL && config->data_path[0] != 0 && out != NULL && *out == NULL;
}
static Result attach_path(AppState *state, const char *path)
{
    size_t size = strlen(path) + 1;
    state->data_path = malloc(size);
    if (state->data_path == NULL) return RESULT_NO_MEMORY;
    memcpy(state->data_path, path, size); return RESULT_OK;
}
Result storage_open(const StorageConfig *config, AppState **out)
{
    FILE *file;
    AppState *state;
    Codec codec;
    Result result;
    if (!config_valid(config, out)) return RESULT_INVALID_ARGUMENT;
    file = fopen(config->data_path, "rb");
    if (file == NULL) return errno == ENOENT ? RESULT_NOT_FOUND : RESULT_IO_ERROR;
    state = calloc(1, sizeof(*state));
    if (state == NULL) { fclose(file); return RESULT_NO_MEMORY; }
    codec.file = file; codec.reading = true; codec.ok = true; codec.error = RESULT_OK;
    encode_state(&codec, state);
    if (codec.ok && fgetc(file) != EOF) codec.ok = false;
    result = ferror(file) ? RESULT_IO_ERROR : (codec.ok ? storage_validate(state) : RESULT_INVALID_DATA);
    if (codec.error != RESULT_OK) result = codec.error;
    if (fclose(file) != 0) result = RESULT_IO_ERROR;
    if (result == RESULT_OK) result = attach_path(state, config->data_path);
    if (result != RESULT_OK) { storage_close(state); return result; }
    *out = state; return RESULT_OK;
}
Result storage_create(const StorageConfig *config, const ManagerSetup *manager, AppState **out)
{
    AppState *state;
    Result result;
    size_t length, i;
    if (!config_valid(config, out) || manager == NULL || manager->username == NULL || manager->password == NULL)
        return RESULT_INVALID_ARGUMENT;
#ifdef _WIN32
    if (GetFileAttributesA(config->data_path) != INVALID_FILE_ATTRIBUTES) return RESULT_ALREADY_EXISTS;
    if (GetLastError() != ERROR_FILE_NOT_FOUND && GetLastError() != ERROR_PATH_NOT_FOUND) return RESULT_IO_ERROR;
#else
    {
        struct stat existing;
        if (lstat(config->data_path, &existing) == 0) return RESULT_ALREADY_EXISTS;
        if (errno != ENOENT) return RESULT_IO_ERROR;
    }
#endif
    length = strlen(manager->username);
    if (length >= PIZZA_LOGIN_CAPACITY || !text_valid(manager->username, length + 1)) return RESULT_INVALID_INPUT;
    length = strlen(manager->password);
    if (length < PIZZA_PASSWORD_MIN_BYTES || length > PIZZA_PASSWORD_MAX_BYTES) return RESULT_INVALID_INPUT;
    for (i = 0; i < length; ++i) if ((unsigned char)manager->password[i] < 32 || (unsigned char)manager->password[i] == 127) return RESULT_INVALID_INPUT;
    state = calloc(1, sizeof(*state));
    if (state == NULL) return RESULT_NO_MEMORY;
    strcpy(state->accounts.manager_username, manager->username);
    state->accounts.manager_configured = true; state->accounts.next_account_id = 1;
    state->menu.next_option_id = 1; state->menu.revision = 1; state->next_order_id = 1;
    result = credential_create(manager->password, &state->accounts.manager_credential);
    if (result == RESULT_OK) result = attach_path(state, config->data_path);
    if (result == RESULT_OK) result = persist(state, state->data_path, true, NULL);
    if (result != RESULT_OK) { storage_close(state); return result; }
    *out = state; return RESULT_OK;
}
