#include "wallet.h"

#include "account.h"

Result wallet_get_balance(const AppState *state, const Session *customer,
                          Money *out_balance)
{
    Customer account;
    Result result;

    if (state == NULL || customer == NULL || out_balance == NULL) {
        return RESULT_INVALID_ARGUMENT;
    }
    if (customer->role != SESSION_CUSTOMER || customer->account_id == 0) {
        return RESULT_PERMISSION_DENIED;
    }

    /* Read the current account status as well as its balance. */
    result = account_get_customer(state, customer, customer->account_id,
                                  &account);
    if (result != RESULT_OK) {
        return result;
    }
    if (!account.active) {
        return RESULT_ACCOUNT_INACTIVE;
    }
    if (account.balance_cents < 0) {
        return RESULT_INVALID_DATA;
    }

    *out_balance = account.balance_cents;
    return RESULT_OK;
}

Result wallet_check_funds(const AppState *state, const Session *customer,
                          Money amount_cents)
{
    Money balance;
    Money remaining;
    Result result;

    if (state == NULL || customer == NULL) {
        return RESULT_INVALID_ARGUMENT;
    }
    if (amount_cents < 0) {
        return RESULT_INVALID_INPUT;
    }

    result = wallet_get_balance(state, customer, &balance);
    if (result != RESULT_OK) {
        return result;
    }
    return wallet_calculate_debit(balance, amount_cents, &remaining);
}
