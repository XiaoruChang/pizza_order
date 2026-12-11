#include "adapters.h"
#include "account.h"
#include "input.h"
#include "menu.h"
#include "pricing.h"
#include "wallet.h"
#include "history.h"
#include "credential.h"
#include "order_flow.h"
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <termios.h>
#include <unistd.h>
#endif

Result adapter_prompt(FILE *input, FILE *output, const char *prompt, char *buffer, size_t capacity, bool secret)
{
    Result result;
    bool hidden = false;
#ifdef _WIN32
    HANDLE console = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode = 0;
#else
    struct termios mode, changed;
#endif
    if (fputs(prompt, output) == EOF || fflush(output) != 0) return RESULT_IO_ERROR;
#ifdef _WIN32
    if (secret && input == stdin && GetConsoleMode(console, &mode))
        hidden = SetConsoleMode(console, mode & ~ENABLE_ECHO_INPUT) != 0;
#else
    if (secret && input == stdin && tcgetattr(STDIN_FILENO, &mode) == 0) {
        changed = mode; changed.c_lflag &= (tcflag_t)~ECHO;
        hidden = tcsetattr(STDIN_FILENO, TCSAFLUSH, &changed) == 0;
    }
#endif
    result = input_read_line(input, buffer, capacity);
    if (hidden) {
#ifdef _WIN32
        if (!SetConsoleMode(console, mode)) result = RESULT_IO_ERROR;
#else
        if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &mode) != 0) result = RESULT_IO_ERROR;
#endif
        fputc('\n', output);
    }
    return result;
}
static int report(FILE *output, Result result)
{
    if (result != RESULT_OK && result != RESULT_END_OF_INPUT) fprintf(output, "%s.\n", result_message(result));
    return result == RESULT_OK || result == RESULT_END_OF_INPUT ? 0 : 1;
}
static Result read_id(FILE *input, FILE *output, const char *prompt, uint64_t min, uint64_t max, uint64_t *out)
{
    char buffer[80];
    Result result = adapter_prompt(input, output, prompt, buffer, sizeof(buffer), false);
    return result == RESULT_OK ? input_parse_u64(buffer, min, max, out) : result;
}
static Result read_money(FILE *input, FILE *output, const char *prompt, Money *out)
{
    char buffer[80];
    Result result = adapter_prompt(input, output, prompt, buffer, sizeof(buffer), false);
    return result == RESULT_OK ? input_parse_money(buffer, out) : result;
}
static void print_money(FILE *output, Money amount)
{
    fprintf(output, "%" PRId64 ".%02" PRId64, amount / 100, amount % 100);
}
static Result profile_input(FILE *input, FILE *output, CustomerProfile *profile)
{
    Result result;
    memset(profile, 0, sizeof(*profile));
    result = adapter_prompt(input, output, "Name: ", profile->name, sizeof(profile->name), false);
    if (result == RESULT_OK) result = adapter_prompt(input, output, "Telephone: ", profile->telephone, sizeof(profile->telephone), false);
    return result;
}
static Result register_input(AdapterContext *context, FILE *input, FILE *output, bool manager)
{
    CustomerRegistration registration;
    char password[PIZZA_PASSWORD_MAX_BYTES + 1] = {0};
    AccountId id;
    Result result = profile_input(input, output, &registration.profile);
    if (result == RESULT_OK) result = adapter_prompt(input, output, "Password (8-64 bytes): ", password, sizeof(password), true);
    registration.password = password;
    if (result == RESULT_OK) result = manager
        ? account_add_customer(context->state, &context->session, &registration, &id)
        : account_register(context->state, &registration, &id);
    credential_wipe(password, sizeof(password));
    if (result == RESULT_OK) fprintf(output, "Customer created. Account ID: %" PRIu64 "\n", id);
    return result;
}
static int register_customer(void *raw, FILE *input, FILE *output)
{
    AdapterContext *context = raw;
    account_logout(&context->session);
    return report(output, register_input(context, input, output, false));
}
static int login_customer(void *raw, FILE *input, FILE *output, AppSession *session)
{
    AdapterContext *context = raw;
    uint64_t id;
    char password[PIZZA_PASSWORD_MAX_BYTES + 1] = {0};
    Result result;
    session->account_id = 0; account_logout(&context->session);
    result = read_id(input, output, "Account ID: ", 1, UINT64_MAX, &id);
    if (result == RESULT_OK) result = adapter_prompt(input, output, "Password: ", password, sizeof(password), true);
    if (result == RESULT_OK) result = account_login_customer(context->state, id, password, &context->session);
    credential_wipe(password, sizeof(password));
    if (result == RESULT_OK) session->account_id = context->session.account_id;
    report(output, result); return result == RESULT_OK ? 0 : 1;
}
static int login_manager(void *raw, FILE *input, FILE *output)
{
    AdapterContext *context = raw;
    char username[PIZZA_LOGIN_CAPACITY], password[PIZZA_PASSWORD_MAX_BYTES + 1] = {0};
    Result result;
    account_logout(&context->session);
    result = adapter_prompt(input, output, "Manager username: ", username, sizeof(username), false);
    if (result == RESULT_OK) result = adapter_prompt(input, output, "Password: ", password, sizeof(password), true);
    if (result == RESULT_OK) result = account_login_manager(context->state, username, password, &context->session);
    credential_wipe(password, sizeof(password));
    report(output, result); return result == RESULT_OK ? 0 : 1;
}
static void logout(void *raw)
{
    AdapterContext *context = raw;
    account_logout(&context->session);
}
/* Match the menu session to the identity authenticated by the adapter. */
static Result customer_match(AdapterContext *context, const AppSession *session)
{
    Customer customer;
    if (session == NULL || context->session.role != SESSION_CUSTOMER ||
        session->account_id == 0 || session->account_id != context->session.account_id) return RESULT_PERMISSION_DENIED;
    return account_get_customer(context->state, &context->session, session->account_id, &customer);
}
static int show_balance(void *raw, const AppSession *session, FILE *input, FILE *output)
{
    AdapterContext *context = raw;
    Money balance;
    Result result = customer_match(context, session);
    (void)input;
    if (result == RESULT_OK) result = wallet_get_balance(context->state, &context->session, &balance);
    if (result == RESULT_OK) { fputs("Balance: ", output); print_money(output, balance); fputc('\n', output); }
    return report(output, result);
}
static int deposit(void *raw, const AppSession *session, FILE *input, FILE *output)
{
    AdapterContext *context = raw;
    Money amount, balance;
    Result result = customer_match(context, session);
    if (result == RESULT_OK) result = read_money(input, output, "Deposit amount: ", &amount);
    if (result == RESULT_OK) result = wallet_deposit(context->state, &context->session, amount, &balance);
    if (result == RESULT_OK) { fputs("New balance: ", output); print_money(output, balance); fputc('\n', output); }
    return report(output, result);
}
static int edit_profile(void *raw, const AppSession *session, FILE *input, FILE *output)
{
    AdapterContext *context = raw;
    CustomerProfile profile;
    Result result = customer_match(context, session);
    if (result == RESULT_OK) result = profile_input(input, output, &profile);
    if (result == RESULT_OK) result = account_update_profile(context->state, &context->session, session->account_id, &profile);
    if (result == RESULT_OK) fputs("Profile saved.\n", output);
    return report(output, result);
}
static bool format_local_time(Timestamp timestamp, char *buffer, size_t capacity)
{
    time_t seconds = (time_t)timestamp;
    struct tm local;
    if (timestamp < 0 || (Timestamp)seconds != timestamp) return false;
#ifdef _WIN32
    if (localtime_s(&local, &seconds) != 0) return false;
#else
    {
        const struct tm *converted = localtime(&seconds);
        if (converted == NULL) return false;
        local = *converted;
    }
#endif
    return strftime(buffer, capacity, "%Y-%m-%d %H:%M:%S", &local) != 0;
}
static void print_order(FILE *output, const Order *order)
{
    char local_time[32];
    size_t i;
    /* UTC remains the storage format; only the displayed value is local. */
    fprintf(output, "Order # %" PRIu64 " | Local time: ", order->order_id);
    fputs(format_local_time(order->created_at_utc, local_time, sizeof(local_time))
          ? local_time : "Unavailable", output);
    fputs(" | Total: ", output);
    print_money(output, order->total_cents); fputc('\n', output);
    for (i = 0; i < order->line_count; ++i) {
        const OrderLine *line = &order->lines[i];
        fprintf(output, "  %u x %s / %s / %s | Subtotal: ", (unsigned int)line->quantity,
                line->crust_name, line->size_name, line->topping_name);
        print_money(output, line->subtotal_cents); fputc('\n', output);
    }
}
static int order_history(void *raw, const AppSession *session, FILE *input, FILE *output)
{
    AdapterContext *context = raw;
    size_t count = 0, i;
    Order *orders = NULL;
    Result result = customer_match(context, session);
    (void)input;
    if (result == RESULT_OK) result = history_list_orders(context->state, &context->session, NULL, 0, &count);
    if (result == RESULT_OK && count != 0) {
        if (count > SIZE_MAX / sizeof(*orders) || (orders = malloc(count * sizeof(*orders))) == NULL) result = RESULT_NO_MEMORY;
        else result = history_list_orders(context->state, &context->session, orders, count, &count);
    }
    if (result == RESULT_OK) {
        if (count == 0) fputs("No orders yet.\n", output);
        for (i = 0; i < count; ++i) print_order(output, &orders[i]);
    }
    free(orders); return report(output, result);
}
static int manage_customers(void *raw, FILE *input, FILE *output)
{
    AdapterContext *context = raw;
    uint64_t choice, id, active;
    Result result;
    for (;;) {
        result = read_id(input, output, "Customers: 1 List, 2 Add, 3 Edit profile, 4 Enable/disable, 0 Back: ", 0, 4, &choice);
        if (result != RESULT_OK || choice == 0) return report(output, result);
        if (choice == 1) {
            size_t count = 0, i;
            Customer *items = NULL;
            result = account_list_customers(context->state, &context->session, true, NULL, 0, &count);
            if (result == RESULT_OK && count != 0) {
                if (count > SIZE_MAX / sizeof(*items) || (items = malloc(count * sizeof(*items))) == NULL) result = RESULT_NO_MEMORY;
                else result = account_list_customers(context->state, &context->session, true, items, count, &count);
            }
            if (result == RESULT_OK) for (i = 0; i < count; ++i) {
                fprintf(output, "%" PRIu64 " | %s | %s | %s | Balance: ", items[i].account_id,
                        items[i].profile.name, items[i].profile.telephone, items[i].active ? "active" : "inactive");
                print_money(output, items[i].balance_cents); fputc('\n', output);
            }
            free(items);
        } else if (choice == 2) result = register_input(context, input, output, true);
        else {
            result = read_id(input, output, "Customer ID: ", 1, UINT64_MAX, &id);
            if (result == RESULT_OK && choice == 3) {
                CustomerProfile profile;
                result = profile_input(input, output, &profile);
                if (result == RESULT_OK) result = account_update_profile(context->state, &context->session, id, &profile);
            } else if (result == RESULT_OK) {
                result = read_id(input, output, "Active (1 yes, 0 no): ", 0, 1, &active);
                if (result == RESULT_OK) result = account_set_active(context->state, &context->session, id, active != 0);
            }
        }
        report(output, result);
        if (result == RESULT_END_OF_INPUT || result == RESULT_IO_ERROR) return result == RESULT_END_OF_INPUT ? 0 : 1;
    }
}
static Result get_options(AdapterContext *context, MenuCategory category, bool all, MenuOption **out, size_t *count)
{
    Result result = menu_list(context->state, category, all, NULL, 0, count);
    *out = NULL;
    if (result != RESULT_OK || *count == 0) return result;
    if (*count > SIZE_MAX / sizeof(**out) || (*out = malloc(*count * sizeof(**out))) == NULL) return RESULT_NO_MEMORY;
    return menu_list(context->state, category, all, *out, *count, count);
}
static int manage_menu(void *raw, FILE *input, FILE *output)
{
    AdapterContext *context = raw;
    uint64_t choice, id, category, active;
    Result result;
    for (;;) {
        result = read_id(input, output, "Menu: 1 List, 2 Add, 3 Edit name/price, 4 Availability, 0 Back: ", 0, 4, &choice);
        if (result != RESULT_OK || choice == 0) return report(output, result);
        if (choice == 1) {
            for (category = MENU_CRUST; category <= MENU_TOPPING; ++category) {
                MenuOption *items = NULL;
                size_t count = 0, i;
                result = get_options(context, (MenuCategory)category, true, &items, &count);
                if (result == RESULT_OK) for (i = 0; i < count; ++i) {
                    fprintf(output, "%" PRIu64 " | category=%u | %s | ", items[i].option_id, (unsigned int)items[i].category, items[i].name);
                    print_money(output, items[i].price_cents);
                    fprintf(output, " | %s\n", items[i].available ? "available" : "unavailable");
                }
                free(items);
                if (result != RESULT_OK) break;
            }
        } else if (choice == 2 || choice == 3) {
            char name[PIZZA_NAME_CAPACITY];
            Money price;
            if (choice == 2) result = read_id(input, output, "Category (1 crust, 2 size, 3 flavour): ", 1, 3, &category);
            else result = read_id(input, output, "Menu option ID: ", 1, UINT64_MAX, &id);
            if (result == RESULT_OK) result = adapter_prompt(input, output, "Name: ", name, sizeof(name), false);
            if (result == RESULT_OK) result = read_money(input, output, "Price: ", &price);
            if (result == RESULT_OK && choice == 2) {
                MenuOptionCreate option = {(MenuCategory)category, name, price};
                result = menu_add(context->state, &context->session, &option, &id);
                if (result == RESULT_OK) fprintf(output, "Menu option created: %" PRIu64 "\n", id);
            } else if (result == RESULT_OK) {
                MenuOptionUpdate update = {name, price};
                result = menu_update(context->state, &context->session, id, &update);
            }
        } else {
            result = read_id(input, output, "Menu option ID: ", 1, UINT64_MAX, &id);
            if (result == RESULT_OK) result = read_id(input, output, "Available (1 yes, 0 no): ", 0, 1, &active);
            if (result == RESULT_OK) result = menu_set_available(context->state, &context->session, id, active != 0);
        }
        report(output, result);
        if (result == RESULT_END_OF_INPUT || result == RESULT_IO_ERROR) return result == RESULT_END_OF_INPUT ? 0 : 1;
    }
}
static OrderFlowQuoteResult flow_quote(void *raw, uint64_t crust, uint64_t size, uint64_t topping, int64_t *price)
{
    AdapterContext *context = raw;
    PizzaConfig config = {crust, size, topping};
    PriceQuote quote;
    Result result = pricing_quote(context->state, &config, 1, &quote);
    if (result == RESULT_OPTION_UNAVAILABLE || result == RESULT_NOT_FOUND) return ORDER_FLOW_QUOTE_UNAVAILABLE;
    if (result != RESULT_OK || quote.menu_revision != context->order_revision) return ORDER_FLOW_QUOTE_FAILED;
    *price = quote.unit_price_cents; return ORDER_FLOW_QUOTE_OK;
}
static OrderFlowResult flow_checkout(void *raw, const OrderFlowCart *cart, uint64_t *out_id)
{
    AdapterContext *context = raw;
    OrderDraft draft = {0};
    OrderQuote quote;
    Result result;
    size_t i;
    if (cart->account_id != context->session.account_id || cart->item_count > PIZZA_MAX_ORDER_LINES) return ORDER_FLOW_CHECKOUT_FAILED;
    draft.line_count = cart->item_count;
    for (i = 0; i < cart->item_count; ++i) {
        draft.lines[i].config.crust_id = cart->items[i].pizza_id;
        draft.lines[i].config.size_id = cart->items[i].size_id;
        draft.lines[i].config.topping_id = cart->items[i].topping_id;
        draft.lines[i].quantity = cart->items[i].quantity;
    }
    result = order_quote(context->state, &draft, &quote);
    if (result == RESULT_OPTION_UNAVAILABLE) return ORDER_FLOW_PRICE_CHANGED;
    if (result != RESULT_OK) return ORDER_FLOW_CHECKOUT_FAILED;
    /* Recheck the revision and prices the customer saw before submitting. */
    if (quote.menu_revision != context->order_revision || quote.total_cents != cart->total_cents) return ORDER_FLOW_PRICE_CHANGED;
    for (i = 0; i < quote.line_count; ++i)
        if (quote.lines[i].unit_price_cents != cart->items[i].unit_price_cents) return ORDER_FLOW_PRICE_CHANGED;
    result = order_submit(context->state, &context->session, &draft, &quote, out_id);
    if (result == RESULT_OK) return ORDER_FLOW_SAVED;
    if (result == RESULT_INSUFFICIENT_FUNDS) return ORDER_FLOW_INSUFFICIENT_BALANCE;
    if (result == RESULT_QUOTE_CHANGED || result == RESULT_OPTION_UNAVAILABLE) return ORDER_FLOW_PRICE_CHANGED;
    return ORDER_FLOW_CHECKOUT_FAILED;
}
static int place_order(void *raw, const AppSession *session, FILE *input, FILE *output)
{
    AdapterContext *context = raw;
    MenuOption *records[3] = {NULL, NULL, NULL};
    OrderFlowOption *options[3] = {NULL, NULL, NULL};
    size_t counts[3] = {0}, i, j;
    Result result = customer_match(context, session);
    OrderFlowResult flow = ORDER_FLOW_CHECKOUT_FAILED;
    OrderFlowServices services = {0};
    if (result == RESULT_OK) result = menu_get_revision(context->state, &context->order_revision);
    for (i = 0; i < 3 && result == RESULT_OK; ++i) {
        result = get_options(context, (MenuCategory)(i + 1), false, &records[i], &counts[i]);
        if (result != RESULT_OK || counts[i] == 0) continue;
        if (counts[i] > SIZE_MAX / sizeof(*options[i]) || (options[i] = malloc(counts[i] * sizeof(*options[i]))) == NULL) { result = RESULT_NO_MEMORY; break; }
        for (j = 0; j < counts[i]; ++j) { options[i][j].id = records[i][j].option_id; options[i][j].label = records[i][j].name; }
    }
    if (result == RESULT_OK) {
        services.pizzas.options = options[0]; services.pizzas.count = counts[0];
        services.sizes.options = options[1]; services.sizes.count = counts[1];
        services.toppings.options = options[2]; services.toppings.count = counts[2];
        services.context = context; services.quote = flow_quote; services.checkout = flow_checkout;
        flow = order_flow_run(input, output, session->account_id, &services);
    }
    for (i = 0; i < 3; ++i) { free(options[i]); free(records[i]); }
    if (result != RESULT_OK) return report(output, result);
    return flow == ORDER_FLOW_SAVED || flow == ORDER_FLOW_CANCELLED ? 0 : 1;
}
/* Lend the manager's snapshot to app.c until release_orders is called. */
static int load_orders(void *raw, const SalesOrder **orders, size_t *count)
{
    AdapterContext *context = raw;
    Result result;
    if (context->snapshot.orders != NULL || context->snapshot.count != 0) return 1;
    result = order_export_sales(context->state, &context->session, &context->snapshot);
    if (result != RESULT_OK) return 1;
    *orders = context->snapshot.orders; *count = context->snapshot.count; return 0;
}
static void release_orders(void *raw, const SalesOrder *orders, size_t count)
{
    AdapterContext *context = raw;
    if (orders == context->snapshot.orders && count == context->snapshot.count) order_sales_snapshot_free(&context->snapshot);
}
void adapters_init(AdapterContext *context, AppState *state, AppServices *services)
{
    memset(context, 0, sizeof(*context)); memset(services, 0, sizeof(*services));
    context->state = state; services->context = context;
    services->register_customer = register_customer; services->login_customer = login_customer;
    services->login_manager = login_manager; services->place_order = place_order;
    services->show_balance = show_balance; services->deposit = deposit; services->order_history = order_history;
    services->edit_profile = edit_profile; services->manage_menu = manage_menu; services->manage_customers = manage_customers;
    services->load_orders = load_orders; services->release_orders = release_orders;
    services->logout = logout;
}
void adapters_clear(AdapterContext *context)
{
    order_sales_snapshot_free(&context->snapshot); account_logout(&context->session);
    memset(context, 0, sizeof(*context));
}
