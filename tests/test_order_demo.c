#if defined(__MINGW32__) && !defined(__USE_MINGW_ANSI_STDIO)
#define __USE_MINGW_ANSI_STDIO 1
#endif

#include "test_support.h"
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

static bool fail_write;
static bool fail_close;
static bool failure_injected;
static unsigned int closes;

static int receipt_fputs(const char *text, FILE *file)
{
    if (fail_write && strcmp(text, "pizza,size,topping,quantity,unit_price_cents\n") == 0) {
        failure_injected = true;
        return EOF;
    }
    return fputs(text, file);
}

static int receipt_fclose(FILE *file)
{
    int result = fclose(file);
    ++closes;
    CHECK(result == 0);
    if (fail_close) {
        failure_injected = true;
        return EOF;
    }
    return result;
}

/* Inject failures only into the demo, using real files for cleanup checks. */
#define fputs receipt_fputs
#define fclose receipt_fclose
#define main order_demo_main
#include "../examples/order_demo.c"
#undef main
#undef fclose
#undef fputs

static void check_failed_checkout(const char *path)
{
    const OrderFlowCart order = {
        .account_id = 1,
        .items = {{.pizza_id = 1, .size_id = 2, .topping_id = 3,
                   .quantity = 2, .unit_price_cents = 2900}},
        .item_count = 1,
        .total_cents = 5800
    };
    DemoAccount account = {10000, path};
    uint64_t confirmation_id = 42;

    failure_injected = false;
    closes = 0;
    CHECK(demo_checkout(&account, &order, &confirmation_id) ==
           ORDER_FLOW_CHECKOUT_FAILED);
    CHECK(failure_injected && closes == 1);
    CHECK(account.balance_cents == 10000);
    CHECK(confirmation_id == 42);

    FILE *receipt = fopen(path, "rb");
    CHECK(receipt == NULL && errno == ENOENT);
}

int main(int argc, char *argv[])
{
    if (argc != 3) {
        fprintf(stderr, "Usage: order-demo-tests <new-write-test-path> <new-close-test-path>\n");
        return 2;
    }

    fail_write = true;
    check_failed_checkout(argv[1]);
    puts("PASS: receipt write failure preserved the balance and confirmation ID and removed the file.");

    fail_write = false;
    fail_close = true;
    check_failed_checkout(argv[2]);
    puts("PASS: receipt close failure preserved the balance and confirmation ID and removed the file.");
    return 0;
}
