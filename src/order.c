#if defined(__MINGW32__) && !defined(__USE_MINGW_ANSI_STDIO)
#define __USE_MINGW_ANSI_STDIO 1
#endif

#include "order.h"

#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stdbool.h>
#include <stdlib.h>

typedef enum {
    INPUT_VALUE,
    INPUT_END,
    INPUT_ERROR
} InputResult;

static InputResult read_number(FILE *input, FILE *output, const char *prompt,
                               int maximum, int *value)
{
    char line[64];

    for (;;) {
        size_t length = 0;
        bool invalid = false;
        int ch;
        const char *start;
        char *end;
        long number;

        if (fputs(prompt, output) == EOF || fflush(output) == EOF) {
            return INPUT_ERROR;
        }
        /* Consume the full line so invalid input cannot spill into the next prompt. */
        while ((ch = fgetc(input)) != '\n' && ch != EOF) {
            if (ch == '\0' || length == sizeof(line) - 1) {
                invalid = true;
            } else {
                line[length++] = (char)ch;
            }
        }
        if (ferror(input)) {
            return INPUT_ERROR;
        }
        if (ch == EOF && length == 0 && !invalid) {
            return INPUT_END;
        }

        line[length] = '\0';
        start = line;
        while (isspace((unsigned char)*start)) {
            ++start;
        }
        errno = 0;
        number = strtol(start, &end, 10);
        if (!invalid && *start >= '0' && *start <= '9' && errno == 0 &&
            number >= 0 && number <= maximum) {
            while (isspace((unsigned char)*end)) {
                ++end;
            }
            if (*end == '\0') {
                *value = (int)number;
                return INPUT_VALUE;
            }
        }
        if (fprintf(output, "Invalid input. Enter digits for a number from 0 to %d.\n",
                    maximum) < 0) {
            return INPUT_ERROR;
        }
    }
}

static InputResult choose_option(FILE *input, FILE *output, const char *title,
                                 OrderOptions options, int *id)
{
    int choice;

    fprintf(output, "\n%s\n", title);
    for (size_t i = 0; i < options.count; ++i) {
        fprintf(output, "  %zu. %s\n", i + 1, options.options[i].label);
    }
    if (ferror(output)) {
        return INPUT_ERROR;
    }
    InputResult result = read_number(input, output, "Choice (0 cancels): ",
                                     (int)options.count, &choice);
    if (result == INPUT_VALUE) {
        *id = choice == 0 ? 0 : options.options[choice - 1].id;
    }
    return result;
}

static OrderResult stopped(FILE *output, InputResult result)
{
    if (result == INPUT_ERROR ||
        fputs("Order cancelled.\n", output) == EOF || fflush(output) == EOF) {
        return ORDER_IO_FAILED;
    }
    return ORDER_CANCELLED;
}

static bool valid_options(OrderOptions options)
{
    if (options.count > INT_MAX ||
        (options.count > 0 && options.options == NULL)) {
        return false;
    }
    for (size_t i = 0; i < options.count; ++i) {
        if (options.options[i].id <= 0 || options.options[i].label == NULL) {
            return false;
        }
    }
    return true;
}

static void print_amount(FILE *output, int64_t cents)
{
    fprintf(output, "%" PRId64 ".%02" PRId64, cents / 100, cents % 100);
}

static const char *option_label(OrderOptions options, int id)
{
    for (size_t i = 0; i < options.count; ++i) {
        if (options.options[i].id == id) {
            return options.options[i].label;
        }
    }
    return "";
}

static void print_order(FILE *output, const Order *order,
                        const OrderServices *services)
{
    fputs("\nOrder summary\n", output);
    for (size_t i = 0; i < order->item_count; ++i) {
        const OrderItem *item = &order->items[i];
        fprintf(output, "%u x %s / %s / %s @ ", item->quantity,
                option_label(services->pizzas, item->pizza_id),
                option_label(services->sizes, item->size_id),
                option_label(services->toppings, item->topping_id));
        print_amount(output, item->unit_price_cents);
        fputc('\n', output);
    }
    fputs("Total: ", output);
    print_amount(output, order->total_cents);
    fputc('\n', output);
}

static OrderResult checkout(FILE *output, const Order *order,
                            const OrderServices *services)
{
    int64_t confirmation_id = 0;
    OrderResult result = services->checkout(services->context, order,
                                            &confirmation_id);
    switch (result) {
    case ORDER_SAVED:
        fprintf(output, "Order saved. Confirmation: %" PRId64 "\n",
                confirmation_id);
        break;
    case ORDER_INSUFFICIENT_BALANCE:
        fputs("Insufficient balance. Order was not placed.\n", output);
        break;
    case ORDER_PRICE_CHANGED:
        fputs("Prices changed. Start a new order to review the new prices.\n",
              output);
        break;
    default:
        fputs("Checkout failed. Order was not placed.\n", output);
        result = ORDER_CHECKOUT_FAILED;
        break;
    }
    /* Preserve the checkout result even if the receipt cannot be printed. */
    fflush(output);
    return result;
}

OrderResult order_run(FILE *input, FILE *output, int account_id,
                      const OrderServices *services)
{
    Order order = {0};
    int choice;
    InputResult result;

    if (input == NULL || output == NULL || account_id <= 0 ||
        services == NULL || services->quote == NULL ||
        services->checkout == NULL || !valid_options(services->pizzas) ||
        !valid_options(services->sizes) || !valid_options(services->toppings)) {
        return ORDER_INVALID_ARGUMENT;
    }
    if (services->pizzas.count == 0 || services->sizes.count == 0 ||
        services->toppings.count == 0) {
        fputs("The menu is currently unavailable.\n", output);
        return ORDER_MENU_FAILED;
    }
    order.account_id = account_id;

    while (order.item_count < ORDER_MAX_ITEMS) {
        OrderItem item = {.unit_price_cents = -1};

        result = choose_option(input, output, "Pizza", services->pizzas,
                               &item.pizza_id);
        if (result != INPUT_VALUE || item.pizza_id == 0) {
            return stopped(output, result);
        }
        result = choose_option(input, output, "Size", services->sizes,
                               &item.size_id);
        if (result != INPUT_VALUE || item.size_id == 0) {
            return stopped(output, result);
        }
        result = choose_option(input, output, "Topping", services->toppings,
                               &item.topping_id);
        if (result != INPUT_VALUE || item.topping_id == 0) {
            return stopped(output, result);
        }
        result = read_number(input, output, "Quantity (0 cancels): ",
                             ORDER_MAX_QUANTITY, &choice);
        if (result != INPUT_VALUE || choice == 0) {
            return stopped(output, result);
        }
        item.quantity = (unsigned int)choice;

        OrderQuoteResult quote = services->quote(services->context,
            item.pizza_id, item.size_id, item.topping_id, &item.unit_price_cents);
        if (quote == ORDER_QUOTE_UNAVAILABLE) {
            fputs("That combination is unavailable. Choose again.\n", output);
            continue;
        }
        /* Check the remaining total capacity before multiplying by quantity. */
        if (quote != ORDER_QUOTE_OK || item.unit_price_cents < 0 ||
            item.unit_price_cents >
                (INT64_MAX - order.total_cents) / item.quantity) {
            fputs("Unable to price this order.\n", output);
            return ORDER_MENU_FAILED;
        }

        order.items[order.item_count++] = item;
        order.total_cents += item.unit_price_cents * item.quantity;
        if (order.item_count == ORDER_MAX_ITEMS) {
            break;
        }
        result = read_number(input, output,
                             "1 Add another pizza, 2 Review, 0 Cancel: ",
                             2, &choice);
        if (result != INPUT_VALUE || choice == 0) {
            return stopped(output, result);
        }
        if (choice == 2) {
            break;
        }
    }

    print_order(output, &order, services);
    if (ferror(output)) {
        return ORDER_IO_FAILED;
    }
    result = read_number(input, output, "1 Confirm and pay, 0 Cancel: ",
                         1, &choice);
    if (result != INPUT_VALUE || choice == 0) {
        return stopped(output, result);
    }
    return checkout(output, &order, services);
}
