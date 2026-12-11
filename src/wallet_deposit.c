#include "wallet.h"
#include "state_private.h"

Result wallet_deposit(AppState *state, const Session *customer, Money amount, Money *out)
{
    AccountStore candidate;
    AccountRecord *record = NULL;
    Money balance;
    Result result;
    size_t i;
    if (state == NULL || customer == NULL || out == NULL) return RESULT_INVALID_ARGUMENT;
    result = state_require_customer(state, customer);
    if (result != RESULT_OK) return result;
    if (amount <= 0) return RESULT_INVALID_INPUT;
    /* Credit the copy so a failed save preserves the live balance. */
    result = account_backend_clone(state, &candidate);
    if (result != RESULT_OK) return result;
    for (i = 0; i < candidate.customer_count; ++i)
        if (candidate.customers[i].account_id == customer->account_id) record = &candidate.customers[i];
    if (record == NULL) { account_backend_dispose(&candidate); return RESULT_NOT_FOUND; }
    if (record->balance_cents < 0) { account_backend_dispose(&candidate); return RESULT_INVALID_DATA; }
    if (record->balance_cents > INT64_MAX - amount) { account_backend_dispose(&candidate); return RESULT_OVERFLOW; }
    balance = record->balance_cents + amount; record->balance_cents = balance;
    result = account_backend_commit(state, &candidate);
    if (result != RESULT_OK) { account_backend_dispose(&candidate); return result; }
    *out = balance; return RESULT_OK;
}
