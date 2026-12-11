#ifndef PIZZA_STATE_PRIVATE_H
#define PIZZA_STATE_PRIVATE_H
#include "storage.h"
#include "account_private.h"
#include "menu_private.h"

struct AppState {
    AccountStore accounts;
    MenuStore menu;
    Order *orders;
    size_t order_count;
    size_t order_capacity;
    OrderId next_order_id;
    char *data_path;
    /* Deterministic fault seam for persistence tests; never serialized. */
    unsigned int fail_next_write;
    unsigned int fail_next_replace;
};
/* Stage a copy and transfer its ownership on a successful commit. */
Result state_clone(const AppState *state, AppState **out);
Result state_commit(AppState *state, AppState *candidate);
AccountRecord *state_find_customer(AppState *state, AccountId id);
Result state_require_customer(const AppState *state, const Session *session);
Result state_require_manager(const Session *session);
#endif
