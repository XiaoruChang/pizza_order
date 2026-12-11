#include "adapters.h"
#include "credential.h"

int main(int argc, char **argv)
{
    AppState *state = NULL;
    StorageConfig config = {argc == 2 ? argv[1] : "pizza.pizza"};
    AdapterContext context;
    AppServices services;
    Result result;
    int status;
    if (argc > 2) { fputs("Usage: pizza_order [data-file]\n", stderr); return 2; }
    result = storage_open(&config, &state);
    /* Create a shop only when its data file is missing. */
    if (result == RESULT_NOT_FOUND) {
        char username[PIZZA_LOGIN_CAPACITY], password[PIZZA_PASSWORD_MAX_BYTES + 1] = {0};
        ManagerSetup setup = {username, password};
        puts("First run: create the manager account. No default password is provided.");
        result = adapter_prompt(stdin, stdout, "Manager username: ", username, sizeof(username), false);
        if (result == RESULT_OK) result = adapter_prompt(stdin, stdout, "Manager password (8-64 bytes): ", password, sizeof(password), true);
        if (result == RESULT_OK) result = storage_create(&config, &setup, &state);
        credential_wipe(password, sizeof(password));
    }
    if (result == RESULT_END_OF_INPUT) return 0;
    if (result != RESULT_OK) { fprintf(stderr, "%s.\n", result_message(result)); return 1; }
    adapters_init(&context, state, &services);
    status = app_run(stdin, stdout, &services);
    adapters_clear(&context); storage_close(state);
    return status;
}
