#ifndef PIZZA_ORDER_FLOW_H
#define PIZZA_ORDER_FLOW_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define ORDER_FLOW_MAX_ITEMS 20
#define ORDER_FLOW_MAX_QUANTITY 99

typedef struct {
    /* IDs are positive and unique within each option list. */
    uint64_t id;
    const char *label;
} OrderFlowOption;

typedef struct {
    const OrderFlowOption *options;
    size_t count;
} OrderFlowOptions;

typedef struct {
    uint64_t pizza_id;
    uint64_t size_id;
    uint64_t topping_id;
    unsigned int quantity;
    int64_t unit_price_cents;
} OrderFlowItem;

typedef struct {
    uint64_t account_id;
    OrderFlowItem items[ORDER_FLOW_MAX_ITEMS];
    size_t item_count;
    int64_t total_cents;
} OrderFlowCart;

typedef enum {
    ORDER_FLOW_QUOTE_OK,
    ORDER_FLOW_QUOTE_UNAVAILABLE,
    ORDER_FLOW_QUOTE_FAILED
} OrderFlowQuoteResult;

typedef enum {
    ORDER_FLOW_SAVED,
    ORDER_FLOW_CANCELLED,
    ORDER_FLOW_INSUFFICIENT_BALANCE,
    ORDER_FLOW_PRICE_CHANGED,
    ORDER_FLOW_CHECKOUT_FAILED,
    ORDER_FLOW_MENU_FAILED,
    ORDER_FLOW_IO_FAILED,
    ORDER_FLOW_INVALID_ARGUMENT
} OrderFlowResult;

typedef struct {
    OrderFlowOptions pizzas;
    OrderFlowOptions sizes;
    OrderFlowOptions toppings;
    void *context;

    /* Look up the chosen combination and return its unit price in cents. */
    OrderFlowQuoteResult (*quote)(void *context, uint64_t pizza_id, uint64_t size_id,
                             uint64_t topping_id, int64_t *unit_price_cents);

    /* Revalidate the quoted prices, check funds, and persist the debit and
       order as one operation. Failure must leave both unchanged.
       Return ORDER_FLOW_SAVED, ORDER_FLOW_INSUFFICIENT_BALANCE, ORDER_FLOW_PRICE_CHANGED
       or ORDER_FLOW_CHECKOUT_FAILED.
       Set confirmation_id to a positive saved order ID on success.
       The order pointer is valid only during the call. */
    OrderFlowResult (*checkout)(void *context, const OrderFlowCart *order,
                            uint64_t *confirmation_id);
} OrderFlowServices;

/* account_id is supplied by the signed-in customer menu. */
OrderFlowResult order_flow_run(FILE *input, FILE *output, uint64_t account_id,
                      const OrderFlowServices *services);

#endif
