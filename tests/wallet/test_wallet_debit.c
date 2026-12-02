#include "wallet.h"

#include <stdio.h>

/* Deliberately independent of account/storage: this executable also verifies
 * that order code can link the pure arithmetic helper on its own. */
int main(void)
{
    static const struct {
        Money balance;
        Money amount;
        Result result;
        Money remaining;
    } cases[] = {
        {3250, 1200, RESULT_OK, 2050},
        {3250, 3250, RESULT_OK, 0},
        {0, 0, RESULT_OK, 0},
        {3250, 0, RESULT_OK, 3250},
        {INT64_MAX, 0, RESULT_OK, INT64_MAX},
        {INT64_MAX, INT64_MAX, RESULT_OK, 0},
        {INT64_MAX, 1, RESULT_OK, INT64_MAX - 1},
        {0, 1, RESULT_INSUFFICIENT_FUNDS, 0},
        {3250, 3251, RESULT_INSUFFICIENT_FUNDS, 0},
        {1, INT64_MAX, RESULT_INSUFFICIENT_FUNDS, 0},
        {-1, 0, RESULT_INVALID_INPUT, 0},
        {0, -1, RESULT_INVALID_INPUT, 0},
        {INT64_MIN, 1, RESULT_INVALID_INPUT, 0},
        {INT64_MAX, INT64_MIN, RESULT_INVALID_INPUT, 0},
        {INT64_MIN, INT64_MIN, RESULT_INVALID_INPUT, 0}
    };
    size_t index;

    for (index = 0; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        Money output = -777;
        Result result = wallet_calculate_debit(cases[index].balance,
                                               cases[index].amount, &output);
        Money expected = cases[index].result == RESULT_OK
                             ? cases[index].remaining : -777;
        if (result != cases[index].result || output != expected) {
            fprintf(stderr, "Debit case %zu failed\n", index);
            return 1;
        }
    }
    if (wallet_calculate_debit(100, 10, NULL) != RESULT_INVALID_ARGUMENT) {
        fputs("NULL output was accepted\n", stderr);
        return 1;
    }

    puts("wallet_debit: 15 boundary cases and NULL output passed");
    return 0;
}
