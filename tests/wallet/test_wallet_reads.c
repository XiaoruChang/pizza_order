#include "wallet.h"

#include "account.h"

#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "Check failed at line %d: %s\n", __LINE__, #condition); \
        return 1; \
    } \
} while (0)

/* Unit-test account boundary only. The opaque token is never dereferenced;
 * no competing AppState layout or production login/storage is defined here. */
static const AppState *expected_state;
static Session expected_session;
static Customer fixture;
static Result lookup_result;
static unsigned int lookup_calls;
static int wrong_lookup;

Result account_get_customer(const AppState *state, const Session *session,
                            AccountId account_id, Customer *out_customer)
{
    ++lookup_calls;
    if (state != expected_state || session == NULL || out_customer == NULL ||
        session->role != expected_session.role ||
        session->account_id != expected_session.account_id ||
        account_id != expected_session.account_id) {
        wrong_lookup = 1;
        return RESULT_INVALID_ARGUMENT;
    }
    if (lookup_result == RESULT_OK) {
        *out_customer = fixture;
    }
    return lookup_result;
}

int main(void)
{
    static const Result failures[] = {
        RESULT_NOT_FOUND, RESULT_PERMISSION_DENIED, RESULT_ACCOUNT_INACTIVE,
        RESULT_IO_ERROR, RESULT_INVALID_DATA
    };
    Session customer = {42, SESSION_CUSTOMER};
    Session manager = {0, SESSION_MANAGER};
    Session logged_out = {0, SESSION_NONE};
    Session zero_id = {0, SESSION_CUSTOMER};
    Money balance = -777;
    size_t index;
    void *state_token = malloc(1);

    CHECK(state_token != NULL);
    expected_state = state_token;
    expected_session = customer;
    fixture.account_id = customer.account_id;
    fixture.active = true;
    fixture.balance_cents = 3250;
    lookup_result = RESULT_OK;

    CHECK(wallet_get_balance(NULL, &customer, &balance) == RESULT_INVALID_ARGUMENT);
    CHECK(wallet_get_balance(expected_state, NULL, &balance) == RESULT_INVALID_ARGUMENT);
    CHECK(wallet_get_balance(expected_state, &customer, NULL) == RESULT_INVALID_ARGUMENT);
    CHECK(wallet_check_funds(NULL, &customer, 1) == RESULT_INVALID_ARGUMENT);
    CHECK(wallet_check_funds(expected_state, NULL, 1) == RESULT_INVALID_ARGUMENT);
    CHECK(wallet_check_funds(expected_state, &customer, -1) == RESULT_INVALID_INPUT);
    CHECK(balance == -777 && lookup_calls == 0);

    CHECK(wallet_get_balance(expected_state, &manager, &balance) == RESULT_PERMISSION_DENIED);
    CHECK(wallet_get_balance(expected_state, &logged_out, &balance) == RESULT_PERMISSION_DENIED);
    CHECK(wallet_get_balance(expected_state, &zero_id, &balance) == RESULT_PERMISSION_DENIED);
    CHECK(wallet_check_funds(expected_state, &manager, 0) == RESULT_PERMISSION_DENIED);
    CHECK(wallet_check_funds(expected_state, &logged_out, 0) == RESULT_PERMISSION_DENIED);
    CHECK(wallet_check_funds(expected_state, &zero_id, 0) == RESULT_PERMISSION_DENIED);
    CHECK(balance == -777 && lookup_calls == 0);

    CHECK(wallet_get_balance(expected_state, &customer, &balance) == RESULT_OK);
    CHECK(balance == 3250);
    balance = 1; /* A returned value cannot modify the account. */
    CHECK(fixture.balance_cents == 3250);
    CHECK(wallet_check_funds(expected_state, &customer, 0) == RESULT_OK);
    CHECK(wallet_check_funds(expected_state, &customer, 3250) == RESULT_OK);
    CHECK(wallet_check_funds(expected_state, &customer, 3251) == RESULT_INSUFFICIENT_FUNDS);
    CHECK(wallet_check_funds(expected_state, &customer, INT64_MAX) == RESULT_INSUFFICIENT_FUNDS);
    CHECK(fixture.balance_cents == 3250);

    fixture.balance_cents = 0;
    CHECK(wallet_get_balance(expected_state, &customer, &balance) == RESULT_OK);
    CHECK(balance == 0);
    CHECK(wallet_check_funds(expected_state, &customer, 0) == RESULT_OK);
    CHECK(wallet_check_funds(expected_state, &customer, 1) == RESULT_INSUFFICIENT_FUNDS);
    fixture.balance_cents = INT64_MAX;
    CHECK(wallet_check_funds(expected_state, &customer, INT64_MAX) == RESULT_OK);

    /* A previously valid session must re-read the account on each call. */
    fixture.active = false;
    balance = -777;
    CHECK(wallet_get_balance(expected_state, &customer, &balance) == RESULT_ACCOUNT_INACTIVE);
    CHECK(wallet_check_funds(expected_state, &customer, 0) == RESULT_ACCOUNT_INACTIVE);
    CHECK(balance == -777 && fixture.balance_cents == INT64_MAX);
    fixture.active = true;
    fixture.balance_cents = -1;
    CHECK(wallet_get_balance(expected_state, &customer, &balance) == RESULT_INVALID_DATA);
    CHECK(wallet_check_funds(expected_state, &customer, 0) == RESULT_INVALID_DATA);
    CHECK(balance == -777);

    for (index = 0; index < sizeof(failures) / sizeof(failures[0]); ++index) {
        lookup_result = failures[index];
        CHECK(wallet_get_balance(expected_state, &customer, &balance) == failures[index]);
        CHECK(wallet_check_funds(expected_state, &customer, 0) == failures[index]);
        CHECK(balance == -777);
    }
    CHECK(!wrong_lookup);
    free(state_token);
    puts("wallet_reads: parameter, role, active-account, balance and error cases passed");
    return 0;
}
