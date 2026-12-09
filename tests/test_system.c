#include "account.h"
#include "wallet.h"
#include "menu.h"
#include "pricing.h"
#include "history.h"
#include "order.h"
#include "state_private.h"
#include "adapters.h"
#include "test_support.h"
#ifdef _WIN32
#include <windows.h>
#endif

static void expect_disk(const StorageConfig *config, Money balance, size_t count)
{
    AppState *disk = NULL;
    Session customer;
    Money actual;
    CHECK(storage_open(config, &disk) == RESULT_OK);
    CHECK(account_login_customer(disk, 1, "customer-pass", &customer) == RESULT_OK);
    CHECK(wallet_get_balance(disk, &customer, &actual) == RESULT_OK && actual == balance);
    CHECK(disk->order_count == count);
    storage_close(disk);
}
static void run_adapter(AdapterContext *context, AppServices *services, const char *script)
{
    FILE *input = tmpfile(), *output = tmpfile();
    CHECK(input != NULL && output != NULL);
    CHECK(fputs(script, input) >= 0); rewind(input);
    CHECK(app_run(input, output, services) == 0);
    CHECK(context->snapshot.orders == NULL);
    CHECK(context->session.role == SESSION_NONE && context->session.account_id == 0);
    CHECK(fclose(input) == 0 && fclose(output) == 0);
}

static int logout_probes;
static int check_logged_out(void *raw, FILE *input, FILE *output)
{
    AdapterContext *context = raw;
    Money balance = -1;
    (void)input; (void)output;
    /* Invoked from the main menu, before another login or adapters_clear. */
    CHECK(context->session.role == SESSION_NONE && context->session.account_id == 0);
    CHECK(wallet_get_balance(context->state, &context->session, &balance) == RESULT_PERMISSION_DENIED);
    ++logout_probes;
    return 0;
}

static void test_adapter_logout(AdapterContext *context, AppServices *services)
{
    AppAction registration = services->register_customer;
    services->register_customer = check_logged_out;
    run_adapter(context, services, "1\n1\ncustomer-pass\n0\n3\n0\n");
    run_adapter(context, services, "2\nmanager\nmanager-pass\n0\n3\n0\n");
    CHECK(logout_probes == 2);
    services->register_customer = registration;
    run_adapter(context, services, "1\n1\ncustomer-pass\n"); /* EOF in customer menu. */
    run_adapter(context, services, "2\nmanager\nmanager-pass\n"); /* EOF in manager menu. */
}

int main(int argc, char **argv)
{
    AppState *state = NULL, *other = NULL;
    StorageConfig config;
    ManagerSetup setup = {"manager", "manager-pass"};
    CustomerRegistration registration = {{"Alice", "123"}, "customer-pass"};
    Session manager, customer, second;
    AccountId id, second_id;
    MenuOptionId crust, size, topping;
    MenuOptionCreate option = {MENU_CRUST, "Crust", 1000};
    MenuOptionUpdate update = {"Renamed", 2000};
    OrderDraft draft = {0};
    OrderQuote quote, tampered;
    Order order, history[2];
    OrderId order_id = 999;
    Money balance = -1;
    size_t count = 0;
    SalesSnapshot snapshot = {0};
    SalesReport sales = {0};
    AdapterContext context;
    AppServices services;
    CHECK(argc == 2); config.data_path = argv[1];
    remove(config.data_path); /* Dedicated build-directory fixture. */
    CHECK(storage_open(&config, &state) == RESULT_NOT_FOUND && state == NULL);
    CHECK(storage_create(&config, &setup, &state) == RESULT_OK);
    CHECK(storage_create(&config, &setup, &other) == RESULT_ALREADY_EXISTS && other == NULL);
    {
        StorageConfig directory = {"."};
        CHECK(storage_create(&directory, &setup, &other) == RESULT_ALREADY_EXISTS && other == NULL);
    }
    CHECK(storage_validate(state) == RESULT_OK);
    CHECK(account_login_manager(state, "manager", "manager-pass", &manager) == RESULT_OK);
    CHECK(account_register(state, &registration, &id) == RESULT_OK && id == 1);
    CHECK(account_register(state, &registration, &second_id) == RESULT_OK && second_id == 2);
    CHECK(memcmp(state->accounts.customers[0].credential.salt, state->accounts.customers[1].credential.salt, 16) != 0);
    CHECK(account_login_customer(state, id, "customer-pass", &customer) == RESULT_OK);
    CHECK(account_login_customer(state, second_id, "customer-pass", &second) == RESULT_OK);
    CHECK(menu_add(state, &manager, &option, &crust) == RESULT_OK);
    option.category = MENU_SIZE; option.name = "Size"; option.price_cents = 200;
    CHECK(menu_add(state, &manager, &option, &size) == RESULT_OK);
    option.category = MENU_TOPPING; option.name = "Flavour"; option.price_cents = 300;
    CHECK(menu_add(state, &manager, &option, &topping) == RESULT_OK);
    draft.line_count = 1; draft.lines[0].config.crust_id = crust;
    draft.lines[0].config.size_id = size; draft.lines[0].config.topping_id = topping; draft.lines[0].quantity = 2;
    CHECK(order_quote(state, &draft, &quote) == RESULT_OK && quote.total_cents == 3000);
    CHECK(order_submit(state, &customer, &draft, &quote, &order_id) == RESULT_INSUFFICIENT_FUNDS && order_id == 999);
    CHECK(wallet_deposit(state, &customer, 10000, &balance) == RESULT_OK && balance == 10000);
    CHECK(wallet_deposit(state, &manager, 100, &balance) == RESULT_PERMISSION_DENIED);
    CHECK(wallet_deposit(state, &customer, 0, &balance) == RESULT_INVALID_INPUT);
    CHECK(wallet_deposit(state, &customer, INT64_MAX, &balance) == RESULT_OVERFLOW && balance == 10000);
#ifdef _WIN32
    {
        HANDLE locked = CreateFileA(config.data_path, GENERIC_READ, FILE_SHARE_READ,
                                    NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        CHECK(locked != INVALID_HANDLE_VALUE);
        balance = -1;
        CHECK(wallet_deposit(state, &customer, 100, &balance) == RESULT_IO_ERROR && balance == -1);
        CHECK(CloseHandle(locked));
        CHECK(wallet_get_balance(state, &customer, &balance) == RESULT_OK && balance == 10000);
        expect_disk(&config, 10000, 0);
    }
#endif
    {
        uint64_t next = state->next_order_id;
        state->next_order_id = UINT64_MAX;
        CHECK(order_submit(state, &customer, &draft, &quote, &order_id) == RESULT_OVERFLOW);
        state->next_order_id = next;
    }
    tampered = quote; strcpy(tampered.lines[0].topping_name, "Forged");
    CHECK(order_submit(state, &customer, &draft, &tampered, &order_id) == RESULT_QUOTE_CHANGED);
    state->fail_next_write = 1;
    CHECK(order_submit(state, &customer, &draft, &quote, &order_id) == RESULT_IO_ERROR && order_id == 999);
    CHECK(state->order_count == 0 && state->next_order_id == 1);
    expect_disk(&config, 10000, 0);
    state->fail_next_replace = 1;
    CHECK(order_submit(state, &customer, &draft, &quote, &order_id) == RESULT_IO_ERROR && order_id == 999);
    expect_disk(&config, 10000, 0);
    CHECK(order_submit(state, &customer, &draft, &quote, &order_id) == RESULT_OK && order_id == 1);
    CHECK(wallet_get_balance(state, &customer, &balance) == RESULT_OK && balance == 7000);
    CHECK(order_get(state, &second, order_id, &order) == RESULT_PERMISSION_DENIED);
    CHECK(history_list_orders(state, &second, NULL, 0, &count) == RESULT_OK && count == 0);
    CHECK(order_get(state, &customer, order_id, &order) == RESULT_OK && order.created_at_utc > 0);
    CHECK(order_export_sales(state, &customer, &snapshot) == RESULT_PERMISSION_DENIED);
    CHECK(order_export_sales(state, &manager, &snapshot) == RESULT_OK);
    CHECK(sales_report_build(snapshot.orders, snapshot.count, &sales) == SALES_OK && sales.revenue_cents == 3000 && sales.quantity == 2);
    sales_report_free(&sales);
    CHECK(menu_update(state, &manager, topping, &update) == RESULT_OK);
    CHECK(order_submit(state, &customer, &draft, &quote, &order_id) == RESULT_QUOTE_CHANGED);
    CHECK(order_get(state, &customer, 1, &order) == RESULT_OK && strcmp(order.lines[0].topping_name, "Flavour") == 0 && order.total_cents == 3000);
    CHECK(menu_set_available(state, &manager, topping, false) == RESULT_OK);
    CHECK(order_submit(state, &customer, &draft, &quote, &order_id) == RESULT_OPTION_UNAVAILABLE);
    CHECK(menu_set_available(state, &manager, topping, true) == RESULT_OK);
    CHECK(order_quote(state, &draft, &quote) == RESULT_OK && quote.total_cents == 6400);
    CHECK(order_submit(state, &customer, &draft, &quote, &order_id) == RESULT_OK && order_id == 2);
    CHECK(history_list_orders(state, &customer, history, 1, &count) == RESULT_BUFFER_TOO_SMALL && count == 2);
    CHECK(history_list_orders(state, &customer, history, 2, &count) == RESULT_OK && history[0].order_id == 2 && history[1].order_id == 1);
    state->fail_next_replace = 1;
    balance = -1;
    CHECK(wallet_deposit(state, &customer, 100, &balance) == RESULT_IO_ERROR && balance == -1);
    state->fail_next_write = 1;
    CHECK(menu_update(state, &manager, topping, &update) == RESULT_IO_ERROR);
    CHECK(account_set_active(state, &manager, id, false) == RESULT_OK);
    CHECK(wallet_get_balance(state, &customer, &balance) == RESULT_ACCOUNT_INACTIVE);
    count = 777;
    CHECK(history_list_orders(state, &customer, NULL, 0, &count) == RESULT_ACCOUNT_INACTIVE && count == 777);
    CHECK(account_set_active(state, &manager, id, true) == RESULT_OK);
    CHECK(storage_validate(state) == RESULT_OK);
    {
        draft.line_count = PIZZA_MAX_ORDER_LINES + 1;
        CHECK(order_quote(state, &draft, &quote) == RESULT_CAPACITY_EXCEEDED);
        draft.line_count = 1; draft.lines[0].quantity = 100;
        CHECK(order_quote(state, &draft, &quote) == RESULT_CAPACITY_EXCEEDED);
    }
    storage_close(state); state = NULL;
    CHECK(snapshot.count == 1 && snapshot.orders[0].lines[0].revenue_cents == 3000);
    order_sales_snapshot_free(&snapshot); order_sales_snapshot_free(&snapshot);
    CHECK(storage_open(&config, &state) == RESULT_OK);
    CHECK(account_login_customer(state, id, "customer-pass", &customer) == RESULT_OK);
    CHECK(wallet_get_balance(state, &customer, &balance) == RESULT_OK && balance == 600);
    CHECK(history_list_orders(state, &customer, NULL, 0, &count) == RESULT_OK && count == 2);
    adapters_init(&context, state, &services);
    test_adapter_logout(&context, &services);
    run_adapter(&context, &services, "1\n1\ncustomer-pass\n3\n100\n2\n4\n0\n2\nmanager\nmanager-pass\n3\n0\n0\n");
    CHECK(wallet_get_balance(state, &customer, &balance) == RESULT_OK && balance == 10600);
    adapters_clear(&context);
    /* Corrupt counters, references and historical arithmetic must be rejected. */
    state->orders[0].lines[0].subtotal_cents++;
    CHECK(storage_validate(state) == RESULT_INVALID_DATA); state->orders[0].lines[0].subtotal_cents--;
    state->menu.next_option_id = topping;
    CHECK(storage_validate(state) == RESULT_INVALID_DATA); state->menu.next_option_id = topping + 1;
    CHECK(storage_validate(state) == RESULT_OK);
    storage_close(state); state = NULL;
    {
        FILE *file = fopen(config.data_path, "wb");
        CHECK(file != NULL && fputs("PIZZA01\n", file) >= 0 && fclose(file) == 0);
        CHECK(storage_open(&config, &state) == RESULT_INVALID_DATA && state == NULL);
    }
    CHECK(remove(config.data_path) == 0);
    puts("system: persistence, checkout, rollback, permissions, snapshots and adapters passed");
    return 0;
}
