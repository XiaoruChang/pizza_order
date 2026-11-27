#ifndef PIZZA_ORDER_H
#define PIZZA_ORDER_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define ORDER_MAX_ITEMS 20
#define ORDER_MAX_QUANTITY 99

typedef struct {
    /* IDs are positive and unique within each option list. */
    int id;
    const char *label;
} OrderOption;

typedef struct {
    const OrderOption *options;
    size_t count;
} OrderOptions;

typedef struct {
    int pizza_id;
    int size_id;
    int topping_id;
    unsigned int quantity;
    int64_t unit_price_cents;
} OrderItem;

typedef struct {
    int account_id;
    OrderItem items[ORDER_MAX_ITEMS];
    size_t item_count;
    int64_t total_cents;
} Order;

typedef enum {
    ORDER_QUOTE_OK,
    ORDER_QUOTE_UNAVAILABLE,
    ORDER_QUOTE_FAILED
} OrderQuoteResult;

typedef enum {
    ORDER_SAVED,
    ORDER_CANCELLED,
    ORDER_INSUFFICIENT_BALANCE,
    ORDER_PRICE_CHANGED,
    ORDER_CHECKOUT_FAILED,
    ORDER_MENU_FAILED,
    ORDER_IO_FAILED,
    ORDER_INVALID_ARGUMENT
} OrderResult;

typedef struct {
    OrderOptions pizzas;
    OrderOptions sizes;
    OrderOptions toppings;
    void *context;

    /* Look up the chosen combination and return its unit price in cents. */
    OrderQuoteResult (*quote)(void *context, int pizza_id, int size_id,
                             int topping_id, int64_t *unit_price_cents);

    /* Revalidate the quoted prices, check funds, and persist the debit and
       order as one operation. Failure must leave both unchanged.
       Return ORDER_SAVED, ORDER_INSUFFICIENT_BALANCE, ORDER_PRICE_CHANGED
       or ORDER_CHECKOUT_FAILED.
       Set confirmation_id to a positive saved order ID on success.
       The order pointer is valid only during the call. */
    OrderResult (*checkout)(void *context, const Order *order,
                            int64_t *confirmation_id);
} OrderServices;

/* account_id is supplied by the signed-in customer menu. */
OrderResult order_run(FILE *input, FILE *output, int account_id,
                      const OrderServices *services);

#endif
