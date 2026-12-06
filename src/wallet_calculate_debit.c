#include "wallet.h"

Result wallet_calculate_debit(Money balance_cents, Money amount_cents,
                             Money *out_new_balance)
{
    if (out_new_balance == NULL) {
        return RESULT_INVALID_ARGUMENT;
    }
    if (balance_cents < 0 || amount_cents < 0) {
        return RESULT_INVALID_INPUT;
    }
    if (amount_cents > balance_cents) {
        return RESULT_INSUFFICIENT_FUNDS;
    }

    /* Both operands are nonnegative and amount <= balance, so this cannot
     * overflow. Publish only after every check has succeeded. */
    *out_new_balance = balance_cents - amount_cents;
    return RESULT_OK;
}
