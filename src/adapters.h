#ifndef PIZZA_ADAPTERS_H
#define PIZZA_ADAPTERS_H
#include "app.h"
#include "order.h"
#include "storage.h"
/* Session and snapshot ownership for the terminal callbacks. */
typedef struct {
    AppState *state;
    Session session;
    SalesSnapshot snapshot;
    uint64_t order_revision;
} AdapterContext;
Result adapter_prompt(FILE *input, FILE *output, const char *prompt, char *buffer, size_t capacity, bool secret);
void adapters_init(AdapterContext *context, AppState *state, AppServices *services);
void adapters_clear(AdapterContext *context);
#endif
