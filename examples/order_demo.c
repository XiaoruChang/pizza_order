#if defined(__MINGW32__) && !defined(__USE_MINGW_ANSI_STDIO)
#define __USE_MINGW_ANSI_STDIO 1
#endif

#include "order_flow.h"

#include <inttypes.h>
#include <stdbool.h>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
#endif

#define ARRAY_COUNT(array) (sizeof(array) / sizeof((array)[0]))

typedef struct {
    int64_t balance_cents;
    const char *receipt_path;
} DemoAccount;

static const OrderFlowOption pizzas[] = {
    {1, "Thin and Crispy"}, {2, "Hand Tossed"}, {3, "Pan Pizza"},
    {4, "Whole Wheat"}, {5, "Cheese-Stuffed Crust"}
};
static const OrderFlowOption sizes[] = {{1, "10 inch"}, {2, "12 inch"},
                                   {3, "14 inch"}, {4, "16 inch"}};
static const OrderFlowOption toppings[] = {
    {1, "Supreme"}, {2, "Hawaiian"}, {3, "Margherita"}, {4, "BBQ Chicken"},
    {5, "Pepperoni"}, {6, "Mushroom and Spinach"}, {7, "Four Cheese"}
};

static OrderFlowQuoteResult demo_quote(void *context, uint64_t pizza_id, uint64_t size_id,
                                   uint64_t topping_id, int64_t *price_cents)
{
    static const int pizza_cents[] = {2000, 2500, 2800, 2700, 3200};
    static const int size_cents[] = {0, 500, 1000, 1500};
    static const int topping_cents[] = {800, 600, 400, 700, 700, 500, 900};
    (void)context;

    _Static_assert(ARRAY_COUNT(pizza_cents) == ARRAY_COUNT(pizzas),
                   "Every crust needs a price");
    _Static_assert(ARRAY_COUNT(topping_cents) == ARRAY_COUNT(toppings),
                   "Every topping needs a price");
    if (pizza_id == 0 || pizza_id > ARRAY_COUNT(pizza_cents) ||
        size_id == 0 || size_id > ARRAY_COUNT(size_cents) ||
        topping_id == 0 || topping_id > ARRAY_COUNT(topping_cents)) {
        return ORDER_FLOW_QUOTE_UNAVAILABLE;
    }
    *price_cents = pizza_cents[pizza_id - 1] + size_cents[size_id - 1] +
                   topping_cents[topping_id - 1];
    return ORDER_FLOW_QUOTE_OK;
}

static FILE *open_new_receipt(const char *path)
{
#ifdef _WIN32
    /* Legacy Windows C runtimes require the exclusive-create flag on the descriptor. */
    int fd = _open(path, _O_CREAT | _O_EXCL | _O_WRONLY | _O_TEXT,
                   _S_IREAD | _S_IWRITE);
    if (fd < 0) {
        return NULL;
    }
    FILE *receipt = _fdopen(fd, "w");
    if (receipt == NULL) {
        _close(fd);
        remove(path);
    }
    return receipt;
#else
    return fopen(path, "wx");
#endif
}

static bool write_receipt(FILE *receipt, const OrderFlowCart *order,
                          int64_t remaining_balance)
{
    if (fputs("order_id,account_id,total_cents,balance_after_cents\n", receipt) == EOF ||
        fprintf(receipt, "1,%" PRIu64 ",%" PRId64 ",%" PRId64 "\n",
                order->account_id, order->total_cents, remaining_balance) < 0 ||
        fputs("pizza,size,topping,quantity,unit_price_cents\n", receipt) == EOF) {
        return false;
    }

    for (size_t i = 0; i < order->item_count; ++i) {
        const OrderFlowItem *item = &order->items[i];
        if (fprintf(receipt, "%s,%s,%s,%u,%" PRId64 "\n",
                    pizzas[item->pizza_id - 1].label, sizes[item->size_id - 1].label,
                    toppings[item->topping_id - 1].label, item->quantity,
                    item->unit_price_cents) < 0) {
            return false;
        }
    }
    return true;
}

static OrderFlowResult demo_checkout(void *context, const OrderFlowCart *order,
                                     uint64_t *confirmation_id)
{
    DemoAccount *account = context;
    if (account->balance_cents < order->total_cents) {
        return ORDER_FLOW_INSUFFICIENT_BALANCE;
    }

    /* Each demo run saves one receipt. Only new receipt paths are accepted. */
    FILE *receipt = open_new_receipt(account->receipt_path);
    if (receipt == NULL) {
        perror(account->receipt_path);
        return ORDER_FLOW_CHECKOUT_FAILED;
    }

    int64_t remaining_balance = account->balance_cents - order->total_cents;
    bool written = write_receipt(receipt, order, remaining_balance);
    /* Closing flushes buffered data and may fail after successful writes. */
    int close_result = fclose(receipt);
    if (!written || close_result == EOF) {
        if (remove(account->receipt_path) != 0) {
            perror(account->receipt_path);
        }
        return ORDER_FLOW_CHECKOUT_FAILED;
    }

    account->balance_cents = remaining_balance;
    *confirmation_id = 1;
    return ORDER_FLOW_SAVED;
}

int main(int argc, char *argv[])
{
    if (argc != 2) {
        fprintf(stderr, "Usage: order-demo <new-receipt-path>\n");
        return 2;
    }

    DemoAccount account = {10000, argv[1]};
    OrderFlowServices services = {
        {pizzas, ARRAY_COUNT(pizzas)},
        {sizes, ARRAY_COUNT(sizes)},
        {toppings, ARRAY_COUNT(toppings)},
        &account, demo_quote, demo_checkout
    };

    puts("Pizza ordering demo | Customer 1 | Starting balance: 100.00");
    OrderFlowResult result = order_flow_run(stdin, stdout, 1, &services);
    if (result == ORDER_FLOW_SAVED) {
        printf("Receipt file: %s\n", account.receipt_path);
    }
    return result == ORDER_FLOW_SAVED || result == ORDER_FLOW_CANCELLED ? 0 : 1;
}
