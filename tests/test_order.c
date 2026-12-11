#include "order_flow.h"

#include "test_support.h"
#include <stdbool.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#endif

typedef struct {
    int64_t balance_cents;
    OrderFlowQuoteResult quote_status;
    int unavailable_quotes;
    int64_t price_override;
    OrderFlowResult checkout_status;
    int quote_calls;
    int checkout_calls;
    bool has_saved_order;
    OrderFlowCart saved_order;
} Fixture;

/* Fixed options and a large account ID exercise the standalone cart flow. */
static const uint64_t test_account_id = UINT64_C(4294967373);
static const OrderFlowOption pizzas[] = {{10, "Thin and Crispy"},
                                       {UINT64_MAX, "Hand Tossed"}};
static const OrderFlowOption sizes[] = {{12, "12 inch"}, {16, "16 inch"}};
static const OrderFlowOption toppings[] = {{100, "Hawaiian"}, {200, "Margherita"}};

static OrderFlowQuoteResult quote(void *context, uint64_t pizza, uint64_t size, uint64_t topping,
                              int64_t *price)
{
    Fixture *fixture = context;
    ++fixture->quote_calls;
    if (fixture->unavailable_quotes > 0) {
        --fixture->unavailable_quotes;
        return ORDER_FLOW_QUOTE_UNAVAILABLE;
    }
    if (fixture->quote_status != ORDER_FLOW_QUOTE_OK) {
        return fixture->quote_status;
    }
    CHECK(pizza == 10 || pizza == UINT64_MAX);
    CHECK(size == 12 || size == 16);
    CHECK(topping == 100 || topping == 200);
    *price = fixture->price_override != 0 ? fixture->price_override :
        (pizza == 10 ? 1200 : 1500) + (size == 16 ? 200 : 0) +
        (topping == 200 ? 50 : 0);
    return ORDER_FLOW_QUOTE_OK;
}

static OrderFlowResult save_order(void *context, const OrderFlowCart *order, uint64_t *id)
{
    Fixture *fixture = context;
    ++fixture->checkout_calls;
    if (fixture->checkout_status != ORDER_FLOW_SAVED) {
        return fixture->checkout_status;
    }
    if (fixture->balance_cents < order->total_cents) {
        return ORDER_FLOW_INSUFFICIENT_BALANCE;
    }
    fixture->balance_cents -= order->total_cents;
    fixture->saved_order = *order;
    fixture->has_saved_order = true;
    *id = 42;
    return ORDER_FLOW_SAVED;
}

static OrderFlowServices test_services(Fixture *fixture)
{
    return (OrderFlowServices){
        {pizzas, 2}, {sizes, 2}, {toppings, 2}, fixture, quote, save_order
    };
}

static FILE *test_stream(void)
{
#ifdef _WIN32
    char directory[MAX_PATH];
    char filename[MAX_PATH];
    DWORD length = GetTempPathA(MAX_PATH, directory);
    CHECK(length > 0 && length < MAX_PATH);
    CHECK(GetTempFileNameA(directory, "piz", 0, filename) != 0);
    FILE *stream = fopen(filename, "w+bD");
    if (stream == NULL) {
        DeleteFileA(filename);
    }
#else
    FILE *stream = tmpfile();
#endif
    CHECK(stream != NULL);
    return stream;
}

static OrderFlowResult run(FILE *input, const OrderFlowServices *services,
                       const char *expected_output)
{
    char transcript[8192];
    FILE *output = test_stream();
    rewind(input);
    OrderFlowResult result = order_flow_run(input, output, test_account_id, services);

    rewind(output);
    size_t length = fread(transcript, 1, sizeof(transcript) - 1, output);
    CHECK(!ferror(output));
    transcript[length] = '\0';
    CHECK(strstr(transcript, expected_output) != NULL);
    CHECK(fclose(output) == 0);
    return result;
}

static OrderFlowResult run_script(Fixture *fixture, const char *script,
                              const char *expected_output)
{
    FILE *input = test_stream();
    CHECK(fputs(script, input) >= 0);
    OrderFlowServices services = test_services(fixture);
    OrderFlowResult result = run(input, &services, expected_output);
    CHECK(fclose(input) == 0);
    return result;
}

static void test_success(void)
{
    Fixture fixture = {.balance_cents = 4150};
    CHECK(run_script(&fixture, "1\n1\n1\n2\n1\n2\n2\n2\n1\n2\n1\n",
                      "2 x Thin and Crispy / 12 inch / Hawaiian @ 12.00 each | Subtotal: 24.00\n"
                      "1 x Hand Tossed / 16 inch / Margherita @ 17.50 each | Subtotal: 17.50\n"
                      "Total: 41.50\n1 Confirm and pay, 0 Cancel: "
                      "Order saved. Confirmation: 42\n") == ORDER_FLOW_SAVED);
    CHECK(fixture.quote_calls == 2);
    CHECK(fixture.checkout_calls == 1 && fixture.has_saved_order);
    CHECK(fixture.balance_cents == 0);
    const OrderFlowCart *saved = &fixture.saved_order;
    CHECK(saved->account_id == test_account_id && saved->item_count == 2);
    CHECK(saved->total_cents == 4150);
    CHECK(saved->items[0].quantity == 2 && saved->items[0].unit_price_cents == 1200);
    CHECK(saved->items[1].pizza_id == UINT64_MAX && saved->items[1].size_id == 16);
    CHECK(saved->items[1].topping_id == 200 && saved->items[1].quantity == 1);
    CHECK(saved->items[1].unit_price_cents == 1750);
}

static void test_cancel(void)
{
    const char *scripts[] = {
        "0\n", "1\n0\n", "1\n1\n0\n", "1\n1\n1\n0\n",
        "1\n1\n1\n1\n0\n", "1\n1\n1\n1\n2\n0\n", "1\n1\n1\n1\n2\n"
    };
    for (size_t i = 0; i < sizeof(scripts) / sizeof(scripts[0]); ++i) {
        Fixture fixture = {.balance_cents = 3000};
        CHECK(run_script(&fixture, scripts[i], "Order cancelled.") == ORDER_FLOW_CANCELLED);
        CHECK(fixture.checkout_calls == 0 && !fixture.has_saved_order);
        CHECK(fixture.balance_cents == 3000);
    }
}

static void test_retry(void)
{
    Fixture fixture = {.balance_cents = 3000, .unavailable_quotes = 1};
    CHECK(run_script(&fixture,
                      "99999999999999999999999999999999999999999999999999999999999999999\n"
                      "2x\n3\n1\n1\n1\n-1\n100\n1\n1\n1\n1\n1\n2\n1",
                      "That combination is unavailable.") == ORDER_FLOW_SAVED);
    CHECK(fixture.quote_calls == 2 && fixture.checkout_calls == 1);
    CHECK(fixture.saved_order.item_count == 1 && fixture.balance_cents == 1800);
}

static void test_malformed_input_at_each_prompt(void)
{
    static const char script[] =
        "\nabc\n+1\n1\0junk\n  1  \n"
        "1.0\n1\n"
        "1 extra\n1\n"
        "100\n-1\n1\n"
        "3\n2\n"
        "-0\n2\n1x\n1\n";
    Fixture fixture = {.balance_cents = 1200};
    OrderFlowServices services = test_services(&fixture);
    FILE *input = test_stream();
    CHECK(fwrite(script, 1, sizeof(script) - 1, input) == sizeof(script) - 1);
    CHECK(run(input, &services, "Invalid input.") == ORDER_FLOW_SAVED);
    CHECK(fclose(input) == 0);
    CHECK(fixture.quote_calls == 1 && fixture.checkout_calls == 1);
    CHECK(fixture.balance_cents == 0 && fixture.has_saved_order);

    Fixture cancelled = {.balance_cents = 1200};
    CHECK(run_script(&cancelled, "1\n1\n1\n1\n2\nnot a confirmation",
                      "Order cancelled.") == ORDER_FLOW_CANCELLED);
    CHECK(cancelled.checkout_calls == 0 && !cancelled.has_saved_order);
    CHECK(cancelled.balance_cents == 1200);
}

static void test_checkout_failures(void)
{
    static const char script[] = "1\n1\n1\n1\n2\n1\n";
    Fixture insufficient = {.balance_cents = 1199};
    CHECK(run_script(&insufficient, script, "Insufficient balance.") ==
           ORDER_FLOW_INSUFFICIENT_BALANCE);
    CHECK(insufficient.checkout_calls == 1 && !insufficient.has_saved_order);
    CHECK(insufficient.balance_cents == 1199);

    Fixture failed = {.balance_cents = 3000, .checkout_status = ORDER_FLOW_CHECKOUT_FAILED};
    CHECK(run_script(&failed, script, "Checkout failed.") == ORDER_FLOW_CHECKOUT_FAILED);
    CHECK(failed.checkout_calls == 1 && !failed.has_saved_order);
    CHECK(failed.balance_cents == 3000);

    Fixture changed = {.balance_cents = 3000, .checkout_status = ORDER_FLOW_PRICE_CHANGED};
    CHECK(run_script(&changed, script, "Prices changed.") == ORDER_FLOW_PRICE_CHANGED);
    CHECK(changed.checkout_calls == 1 && !changed.has_saved_order);
    CHECK(changed.balance_cents == 3000);
}

static void test_menu_failures(void)
{
    static const char script[] = "1\n1\n1\n2\n";
    Fixture fixture = {.quote_status = ORDER_FLOW_QUOTE_FAILED};
    CHECK(run_script(&fixture, script, "Unable to price") == ORDER_FLOW_MENU_FAILED);
    CHECK(fixture.checkout_calls == 0);

    fixture.quote_status = ORDER_FLOW_QUOTE_OK;
    fixture.price_override = INT64_MAX;
    CHECK(run_script(&fixture, script, "Unable to price") == ORDER_FLOW_MENU_FAILED);
    CHECK(fixture.checkout_calls == 0);
    CHECK(run_script(&fixture, "1\n1\n1\n1\n1\n1\n1\n1\n1\n",
                      "Unable to price") == ORDER_FLOW_MENU_FAILED);
    CHECK(fixture.checkout_calls == 0);

    FILE *input = test_stream();
    OrderFlowServices services = test_services(&fixture);
    services.pizzas = (OrderFlowOptions){0};
    CHECK(run(input, &services, "menu is currently unavailable") == ORDER_FLOW_MENU_FAILED);
    CHECK(fclose(input) == 0);
}

static void test_cart_limit(void)
{
    Fixture fixture = {.balance_cents = (int64_t)ORDER_FLOW_MAX_ITEMS * 1200};
    FILE *input = test_stream();
    for (size_t i = 0; i < ORDER_FLOW_MAX_ITEMS; ++i) {
        CHECK(fputs("1\n1\n1\n1\n1\n", input) >= 0);
    }
    OrderFlowServices services = test_services(&fixture);
    CHECK(run(input, &services, "Order saved. Confirmation: 42") == ORDER_FLOW_SAVED);
    CHECK(fixture.saved_order.item_count == ORDER_FLOW_MAX_ITEMS);
    CHECK(fixture.checkout_calls == 1 && fixture.balance_cents == 0);
    CHECK(fclose(input) == 0);
}

int main(void)
{
    test_success();
    test_cancel();
    test_retry();
    test_malformed_input_at_each_prompt();
    test_checkout_failures();
    test_menu_failures();
    test_cart_limit();
    puts("All 7 order test groups passed.");
    return 0;
}
