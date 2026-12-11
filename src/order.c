#include "order.h"
#include "history.h"
#include "menu.h"
#include "pricing.h"
#include "wallet.h"
#include "state_private.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>

Result order_quote(const AppState *state, const OrderDraft *draft, OrderQuote *out)
{
    OrderQuote quote = {0};
    Result result;
    size_t i;
    if (state == NULL || draft == NULL || out == NULL) return RESULT_INVALID_ARGUMENT;
    if (draft->line_count > PIZZA_MAX_ORDER_LINES) return RESULT_CAPACITY_EXCEEDED;
    if (draft->line_count == 0) return RESULT_INVALID_INPUT;
    result = menu_get_revision(state, &quote.menu_revision);
    if (result != RESULT_OK) return result;
    quote.line_count = draft->line_count;
    for (i = 0; i < draft->line_count; ++i) {
        const DraftLine *source = &draft->lines[i];
        OrderLine *line = &quote.lines[i];
        PriceQuote price;
        MenuOption option;
        result = pricing_quote(state, &source->config, source->quantity, &price);
        if (result != RESULT_OK) return result;
        if (price.menu_revision != quote.menu_revision) return RESULT_QUOTE_CHANGED;
        /* Capture the names and prices that will appear in order history. */
        line->config = source->config; line->quantity = source->quantity;
        line->unit_price_cents = price.unit_price_cents; line->subtotal_cents = price.subtotal_cents;
        result = menu_get(state, source->config.crust_id, &option);
        if (result != RESULT_OK) return result;
        memcpy(line->crust_name, option.name, sizeof(line->crust_name));
        result = menu_get(state, source->config.size_id, &option);
        if (result != RESULT_OK) return result;
        memcpy(line->size_name, option.name, sizeof(line->size_name));
        result = menu_get(state, source->config.topping_id, &option);
        if (result != RESULT_OK) return result;
        memcpy(line->topping_name, option.name, sizeof(line->topping_name));
        if (quote.total_cents > INT64_MAX - line->subtotal_cents) return RESULT_OVERFLOW;
        quote.total_cents += line->subtotal_cents;
    }
    *out = quote; return RESULT_OK;
}

static bool same_quote(const OrderQuote *left, const OrderQuote *right)
{
    size_t i;
    if (left->menu_revision != right->menu_revision || left->line_count != right->line_count ||
        left->total_cents != right->total_cents) return false;
    for (i = 0; i < left->line_count; ++i) {
        const OrderLine *a = &left->lines[i], *b = &right->lines[i];
        if (a->config.crust_id != b->config.crust_id || a->config.size_id != b->config.size_id ||
            a->config.topping_id != b->config.topping_id || a->quantity != b->quantity ||
            a->unit_price_cents != b->unit_price_cents || a->subtotal_cents != b->subtotal_cents ||
            strncmp(a->crust_name, b->crust_name, PIZZA_NAME_CAPACITY) != 0 ||
            strncmp(a->size_name, b->size_name, PIZZA_NAME_CAPACITY) != 0 ||
            strncmp(a->topping_name, b->topping_name, PIZZA_NAME_CAPACITY) != 0) return false;
    }
    return true;
}

Result order_submit(AppState *state, const Session *customer, const OrderDraft *draft,
                     const OrderQuote *confirmed, OrderId *out_id)
{
    OrderQuote quote;
    AppState *candidate = NULL;
    AccountRecord *account;
    Order *order, *orders;
    OrderId id;
    Money remaining;
    Result result;
    time_t now;
    if (state == NULL || customer == NULL || draft == NULL || confirmed == NULL || out_id == NULL)
        return RESULT_INVALID_ARGUMENT;
    result = state_require_customer(state, customer);
    if (result != RESULT_OK) return result;
    result = order_quote(state, draft, &quote);
    if (result != RESULT_OK) return result;
    if (!same_quote(&quote, confirmed)) return RESULT_QUOTE_CHANGED;
    account = state_find_customer(state, customer->account_id);
    result = wallet_calculate_debit(account->balance_cents, quote.total_cents, &remaining);
    if (result != RESULT_OK) return result;
    if (state->next_order_id == UINT64_MAX || state->next_order_id == 0) return RESULT_OVERFLOW;
    if (state->order_count >= SIZE_MAX / sizeof(Order)) return RESULT_NO_MEMORY;
    now = time(NULL);
    if (now < 0) return RESULT_IO_ERROR;
    /* Stage the paid order, debit and next order ID in one candidate state. */
    result = state_clone(state, &candidate);
    if (result != RESULT_OK) return result;
    orders = realloc(candidate->orders, (candidate->order_count + 1) * sizeof(*orders));
    if (orders == NULL) { storage_close(candidate); return RESULT_NO_MEMORY; }
    candidate->orders = orders; candidate->order_capacity = candidate->order_count + 1;
    order = &candidate->orders[candidate->order_count++];
    memset(order, 0, sizeof(*order));
    id = candidate->next_order_id++;
    order->order_id = id; order->customer_id = customer->account_id;
    order->created_at_utc = (Timestamp)now; order->status = ORDER_PAID;
    order->line_count = quote.line_count; order->total_cents = quote.total_cents;
    memcpy(order->lines, quote.lines, quote.line_count * sizeof(*quote.lines));
    account = state_find_customer(candidate, customer->account_id);
    account->balance_cents = remaining;
    result = state_commit(state, candidate);
    if (result != RESULT_OK) { storage_close(candidate); return result; }
    *out_id = id; return RESULT_OK;
}

Result order_get(const AppState *state, const Session *session, OrderId id, Order *out)
{
    size_t i;
    Result result;
    if (state == NULL || session == NULL || out == NULL) return RESULT_INVALID_ARGUMENT;
    if (session->role == SESSION_CUSTOMER) result = state_require_customer(state, session);
    else result = state_require_manager(session);
    if (result != RESULT_OK) return result;
    if (id == 0) return RESULT_INVALID_INPUT;
    for (i = 0; i < state->order_count; ++i) {
        if (state->orders[i].order_id != id) continue;
        if (session->role == SESSION_CUSTOMER && state->orders[i].customer_id != session->account_id)
            return RESULT_PERMISSION_DENIED;
        *out = state->orders[i]; return RESULT_OK;
    }
    return RESULT_NOT_FOUND;
}

Result history_list_orders(const AppState *state, const Session *customer, Order *out,
                            size_t capacity, size_t *out_count)
{
    size_t i, required = 0, written = 0;
    Result result;
    if (state == NULL || customer == NULL || out_count == NULL || (out == NULL && capacity != 0))
        return RESULT_INVALID_ARGUMENT;
    result = state_require_customer(state, customer);
    if (result != RESULT_OK) return result;
    /* Count this customer's orders first so callers can allocate the result. */
    for (i = 0; i < state->order_count; ++i)
        if (state->orders[i].customer_id == customer->account_id) ++required;
    if (out == NULL) { *out_count = required; return RESULT_OK; }
    if (capacity < required) { *out_count = required; return RESULT_BUFFER_TOO_SMALL; }
    for (i = 0; i < state->order_count; ++i) {
        size_t position = written;
        if (state->orders[i].customer_id != customer->account_id) continue;
        /* Keep the copied orders in newest-first order. */
        while (position > 0 && out[position - 1].order_id < state->orders[i].order_id) {
            out[position] = out[position - 1]; --position;
        }
        out[position] = state->orders[i]; ++written;
    }
    *out_count = written; return RESULT_OK;
}

void order_sales_snapshot_free(SalesSnapshot *snapshot)
{
    size_t i;
    if (snapshot == NULL) return;
    for (i = 0; i < snapshot->count; ++i) free((void *)snapshot->orders[i].lines);
    free((void *)snapshot->orders); memset(snapshot, 0, sizeof(*snapshot));
}

Result order_export_sales(const AppState *state, const Session *manager, SalesSnapshot *out)
{
    SalesSnapshot snapshot = {0};
    SalesOrder *orders;
    size_t i, j;
    Result result;
    if (state == NULL || manager == NULL || out == NULL) return RESULT_INVALID_ARGUMENT;
    result = state_require_manager(manager);
    if (result != RESULT_OK) return result;
    if (out->orders != NULL || out->count != 0) return RESULT_INVALID_ARGUMENT;
    if (state->order_count > SIZE_MAX / sizeof(*orders)) return RESULT_NO_MEMORY;
    orders = state->order_count == 0 ? NULL : calloc(state->order_count, sizeof(*orders));
    if (state->order_count != 0 && orders == NULL) return RESULT_NO_MEMORY;
    snapshot.orders = orders; snapshot.count = state->order_count;
    for (i = 0; i < state->order_count; ++i) {
        const Order *source = &state->orders[i];
        SalesLine *lines = calloc(source->line_count, sizeof(*lines));
        if (lines == NULL) { order_sales_snapshot_free(&snapshot); return RESULT_NO_MEMORY; }
        orders[i].order_id = source->order_id; orders[i].lines = lines; orders[i].line_count = source->line_count;
        switch (source->status) {
        case ORDER_PENDING: orders[i].status = SALES_PENDING; break;
        case ORDER_PAID: orders[i].status = SALES_PAID; break;
        case ORDER_CANCELLED: orders[i].status = SALES_CANCELLED; break;
        case ORDER_REFUNDED: orders[i].status = SALES_REFUNDED; break;
        default: order_sales_snapshot_free(&snapshot); return RESULT_INVALID_DATA;
        }
        for (j = 0; j < source->line_count; ++j) {
            /* Group by flavour ID and use the sale subtotal with quantity included. */
            lines[j].pizza_id = source->lines[j].config.topping_id;
            memcpy(lines[j].pizza_name, source->lines[j].topping_name, sizeof(lines[j].pizza_name));
            lines[j].quantity = source->lines[j].quantity; lines[j].revenue_cents = source->lines[j].subtotal_cents;
        }
    }
    *out = snapshot; return RESULT_OK;
}
