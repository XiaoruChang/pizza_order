#include "pricing.h"

#include "menu.h"
#include "test_support.h"

#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "Check failed at line %d: %s\n", __LINE__, #condition); \
        return 1; \
    } \
} while (0)

/* IDs used by the fixture. None of them is special to the implementation. */
#define CRUST_ID 10u
#define SIZE_ID 11u
#define TOPPING_ID 12u
#define HIDDEN_TOPPING_ID 13u
#define MAX_CRUST_ID 14u
#define FREE_CRUST_ID 15u
#define FREE_SIZE_ID 16u
#define FREE_TOPPING_ID 17u
#define HIDDEN_CRUST_ID 18u
#define HIDDEN_SIZE_ID 19u
#define NEGATIVE_TOPPING_ID 21u

static PizzaConfig make_config(MenuOptionId crust_id, MenuOptionId size_id,
                               MenuOptionId topping_id)
{
    PizzaConfig config;

    config.crust_id = crust_id;
    config.size_id = size_id;
    config.topping_id = topping_id;
    return config;
}

static int build_state(AppState *state)
{
    test_state_init(state);
    CHECK(test_state_append(state, CRUST_ID, MENU_CRUST, "Crust", 1000, true) ==
          RESULT_OK);
    CHECK(test_state_append(state, SIZE_ID, MENU_SIZE, "Size", 200, true) ==
          RESULT_OK);
    CHECK(test_state_append(state, TOPPING_ID, MENU_TOPPING, "Topping", 300,
                            true) == RESULT_OK);
    CHECK(test_state_append(state, HIDDEN_TOPPING_ID, MENU_TOPPING, "Hidden",
                            100, false) == RESULT_OK);
    CHECK(test_state_append(state, MAX_CRUST_ID, MENU_CRUST, "Max", INT64_MAX,
                            true) == RESULT_OK);
    CHECK(test_state_append(state, FREE_CRUST_ID, MENU_CRUST, "Free crust", 0,
                            true) == RESULT_OK);
    CHECK(test_state_append(state, FREE_SIZE_ID, MENU_SIZE, "Free size", 0,
                            true) == RESULT_OK);
    CHECK(test_state_append(state, FREE_TOPPING_ID, MENU_TOPPING,
                            "Free topping", 0, true) == RESULT_OK);
    CHECK(test_state_append(state, HIDDEN_CRUST_ID, MENU_CRUST, "Hidden crust",
                            500, false) == RESULT_OK);
    CHECK(test_state_append(state, HIDDEN_SIZE_ID, MENU_SIZE, "Hidden size",
                            500, false) == RESULT_OK);
    CHECK(test_state_append(state, NEGATIVE_TOPPING_ID, MENU_TOPPING,
                            "Negative", -5, true) == RESULT_OK);
    test_state_set_counters(state, 30, 7);
    return 0;
}

static int test_argument_and_input_checks(void)
{
    AppState state;
    PriceQuote quote;
    PizzaConfig config = make_config(CRUST_ID, SIZE_ID, TOPPING_ID);

    CHECK(build_state(&state) == 0);
    memset(&quote, 0, sizeof(quote));
    quote.menu_revision = 111;
    quote.unit_price_cents = 222;
    quote.subtotal_cents = 333;

    CHECK(pricing_quote(NULL, &config, 1, &quote) == RESULT_INVALID_ARGUMENT);
    CHECK(pricing_quote(&state, NULL, 1, &quote) == RESULT_INVALID_ARGUMENT);
    CHECK(pricing_quote(&state, &config, 1, NULL) == RESULT_INVALID_ARGUMENT);
    CHECK(quote.menu_revision == 111 && quote.unit_price_cents == 222 &&
          quote.subtotal_cents == 333);

    CHECK(pricing_quote(&state, &config, 0, &quote) == RESULT_INVALID_INPUT);
    CHECK(pricing_quote(&state, &config, PIZZA_MAX_LINE_QUANTITY + 1u, &quote) ==
          RESULT_CAPACITY_EXCEEDED);
    CHECK(quote.menu_revision == 111);

    config = make_config(0, SIZE_ID, TOPPING_ID);
    CHECK(pricing_quote(&state, &config, 1, &quote) == RESULT_INVALID_INPUT);
    config = make_config(CRUST_ID, 0, TOPPING_ID);
    CHECK(pricing_quote(&state, &config, 1, &quote) == RESULT_INVALID_INPUT);
    config = make_config(CRUST_ID, SIZE_ID, 0);
    CHECK(pricing_quote(&state, &config, 1, &quote) == RESULT_INVALID_INPUT);

    /* Unknown IDs and category mismatches are distinct errors. */
    config = make_config(99, SIZE_ID, TOPPING_ID);
    CHECK(pricing_quote(&state, &config, 1, &quote) == RESULT_NOT_FOUND);
    config = make_config(SIZE_ID, CRUST_ID, TOPPING_ID);
    CHECK(pricing_quote(&state, &config, 1, &quote) == RESULT_INVALID_INPUT);
    config = make_config(CRUST_ID, TOPPING_ID, SIZE_ID);
    CHECK(pricing_quote(&state, &config, 1, &quote) == RESULT_INVALID_INPUT);
    config = make_config(CRUST_ID, SIZE_ID, HIDDEN_CRUST_ID);
    CHECK(pricing_quote(&state, &config, 1, &quote) == RESULT_INVALID_INPUT);

    /* Unavailable options in any position are rejected, not skipped. */
    config = make_config(HIDDEN_CRUST_ID, SIZE_ID, TOPPING_ID);
    CHECK(pricing_quote(&state, &config, 1, &quote) ==
          RESULT_OPTION_UNAVAILABLE);
    config = make_config(CRUST_ID, HIDDEN_SIZE_ID, TOPPING_ID);
    CHECK(pricing_quote(&state, &config, 1, &quote) ==
          RESULT_OPTION_UNAVAILABLE);
    config = make_config(CRUST_ID, SIZE_ID, HIDDEN_TOPPING_ID);
    CHECK(pricing_quote(&state, &config, 1, &quote) ==
          RESULT_OPTION_UNAVAILABLE);

    /* A negative stored price is corrupt data, never a free item. */
    config = make_config(CRUST_ID, SIZE_ID, NEGATIVE_TOPPING_ID);
    CHECK(pricing_quote(&state, &config, 1, &quote) == RESULT_INVALID_DATA);

    /* A zero or corrupt revision cannot be quoted as the current menu. */
    test_state_set_counters(&state, 30, 0);
    config = make_config(CRUST_ID, SIZE_ID, TOPPING_ID);
    CHECK(pricing_quote(&state, &config, 1, &quote) == RESULT_INVALID_DATA);
    CHECK(quote.menu_revision == 111 && quote.unit_price_cents == 222 &&
          quote.subtotal_cents == 333);

    test_state_dispose(&state);
    return 0;
}

static int test_prices_and_overflow(void)
{
    AppState state;
    PriceQuote quote;
    PizzaConfig config = make_config(CRUST_ID, SIZE_ID, TOPPING_ID);

    CHECK(build_state(&state) == 0);

    /* 1000 + 200 + 300 = 1500 per pizza, 2 pizzas = 3000. */
    memset(&quote, 0, sizeof(quote));
    CHECK(pricing_quote(&state, &config, 2, &quote) == RESULT_OK);
    CHECK(quote.menu_revision == 7);
    CHECK(quote.unit_price_cents == 1500);
    CHECK(quote.subtotal_cents == 3000);

    CHECK(pricing_quote(&state, &config, 1, &quote) == RESULT_OK);
    CHECK(quote.unit_price_cents == 1500);
    CHECK(quote.subtotal_cents == 1500);

    CHECK(pricing_quote(&state, &config, PIZZA_MAX_LINE_QUANTITY, &quote) ==
          RESULT_OK);
    CHECK(quote.subtotal_cents == 1500 * PIZZA_MAX_LINE_QUANTITY);

    /* Free items stay free and do not tickle overflow checks. */
    config = make_config(FREE_CRUST_ID, FREE_SIZE_ID, FREE_TOPPING_ID);
    CHECK(pricing_quote(&state, &config, PIZZA_MAX_LINE_QUANTITY, &quote) ==
          RESULT_OK);
    CHECK(quote.unit_price_cents == 0);
    CHECK(quote.subtotal_cents == 0);

    /* Unit price overflow. */
    config = make_config(MAX_CRUST_ID, SIZE_ID, TOPPING_ID);
    CHECK(pricing_quote(&state, &config, 1, &quote) == RESULT_OVERFLOW);
    config = make_config(MAX_CRUST_ID, FREE_SIZE_ID, TOPPING_ID);
    CHECK(pricing_quote(&state, &config, 1, &quote) == RESULT_OVERFLOW);

    /* Subtotal overflow with an otherwise representable unit price. */
    config = make_config(MAX_CRUST_ID, FREE_SIZE_ID, FREE_TOPPING_ID);
    CHECK(pricing_quote(&state, &config, 1, &quote) == RESULT_OK);
    CHECK(quote.unit_price_cents == INT64_MAX);
    CHECK(quote.subtotal_cents == INT64_MAX);
    CHECK(pricing_quote(&state, &config, 2, &quote) == RESULT_OVERFLOW);
    CHECK(quote.subtotal_cents == INT64_MAX);

    test_state_dispose(&state);
    return 0;
}

static int test_read_only(void)
{
    AppState state;
    PriceQuote quote;
    PizzaConfig config = make_config(CRUST_ID, SIZE_ID, TOPPING_ID);
    MenuOption option;
    uint64_t revision = 0;

    CHECK(build_state(&state) == 0);
    CHECK(pricing_quote(&state, &config, 3, &quote) == RESULT_OK);
    CHECK(menu_get(&state, CRUST_ID, &option) == RESULT_OK);
    CHECK(option.price_cents == 1000);
    CHECK(option.available);
    CHECK(menu_get(&state, TOPPING_ID, &option) == RESULT_OK);
    CHECK(option.price_cents == 300);
    CHECK(menu_get_revision(&state, &revision) == RESULT_OK);
    CHECK(revision == 7);
    CHECK(test_state_commit_calls() == 0);

    test_state_dispose(&state);
    return 0;
}

int main(void)
{
    CHECK(test_argument_and_input_checks() == 0);
    CHECK(test_prices_and_overflow() == 0);
    CHECK(test_read_only() == 0);
    puts("menu_pricing: configuration, availability, category, overflow and "
         "read-only cases passed");
    return 0;
}
