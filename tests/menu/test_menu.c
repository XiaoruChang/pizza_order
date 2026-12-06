#include "menu.h"

#include "test_support.h"

#include <stdio.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "Check failed at line %d: %s\n", __LINE__, #condition); \
        return 1; \
    } \
} while (0)

static const Session manager = {0, SESSION_MANAGER};
static const Session customer = {7, SESSION_CUSTOMER};
static const Session logged_out = {0, SESSION_NONE};
static const Session fake_manager = {5, SESSION_MANAGER};

static MenuOptionCreate make_create(MenuCategory category, const char *name,
                                     Money price_cents)
{
    MenuOptionCreate create;

    create.category = category;
    create.name = name;
    create.price_cents = price_cents;
    return create;
}

static MenuOptionUpdate make_update(const char *name, Money price_cents)
{
    MenuOptionUpdate update;

    update.name = name;
    update.price_cents = price_cents;
    return update;
}

static int test_reads_and_revision(void)
{
    AppState state;
    MenuOption option;
    uint64_t revision = 0;
    size_t count = 99;

    test_state_init(&state);
    CHECK(menu_get_revision(NULL, &revision) == RESULT_INVALID_ARGUMENT);
    CHECK(menu_get_revision(&state, NULL) == RESULT_INVALID_ARGUMENT);
    CHECK(menu_get_revision(&state, &revision) == RESULT_OK);
    CHECK(revision == 1);

    CHECK(menu_get(NULL, 1, &option) == RESULT_INVALID_ARGUMENT);
    CHECK(menu_get(&state, 0, &option) == RESULT_INVALID_INPUT);
    CHECK(menu_get(&state, 1, NULL) == RESULT_INVALID_ARGUMENT);
    CHECK(menu_get(&state, 1, &option) == RESULT_NOT_FOUND);

    CHECK(menu_list(NULL, MENU_CRUST, false, NULL, 0, &count) ==
          RESULT_INVALID_ARGUMENT);
    CHECK(menu_list(&state, MENU_CRUST, false, NULL, 0, NULL) ==
          RESULT_INVALID_ARGUMENT);
    CHECK(menu_list(&state, (MenuCategory)0, false, NULL, 0, &count) ==
          RESULT_INVALID_INPUT);
    CHECK(menu_list(&state, MENU_CRUST, false, NULL, 3, &count) ==
          RESULT_INVALID_ARGUMENT);
    CHECK(menu_list(&state, MENU_CRUST, false, NULL, 0, &count) == RESULT_OK);
    CHECK(count == 0);

    test_state_dispose(&state);
    return 0;
}

static int test_add(void)
{
    AppState state;
    MenuOptionCreate create;
    MenuOptionId option_id = 777;
    MenuOption option;
    uint64_t revision = 0;
    char long_name[PIZZA_NAME_CAPACITY + 1];

    test_state_init(&state);
    create = make_create(MENU_CRUST, "Thin and Crispy", 1000);
    CHECK(menu_add(&state, &manager, &create, &option_id) == RESULT_OK);
    CHECK(option_id == 1);
    create = make_create(MENU_SIZE, "12 inch", 1500);
    CHECK(menu_add(&state, &manager, &create, &option_id) == RESULT_OK);
    CHECK(option_id == 2);
    create = make_create(MENU_TOPPING, "Supreme", 300);
    CHECK(menu_add(&state, &manager, &create, &option_id) == RESULT_OK);
    CHECK(option_id == 3);
    CHECK(menu_get_revision(&state, &revision) == RESULT_OK);
    CHECK(revision == 4);

    CHECK(menu_get(&state, 1, &option) == RESULT_OK);
    CHECK(option.category == MENU_CRUST);
    CHECK(option.price_cents == 1000);
    CHECK(option.available);
    CHECK(strcmp(option.name, "Thin and Crispy") == 0);
    CHECK(menu_get(&state, 2, &option) == RESULT_OK);
    CHECK(option.category == MENU_SIZE);
    CHECK(menu_get(&state, 3, &option) == RESULT_OK);
    CHECK(option.category == MENU_TOPPING);

    /* Returned records are independent copies. */
    option.name[0] = 'X';
    CHECK(menu_get(&state, 1, &option) == RESULT_OK);
    CHECK(strcmp(option.name, "Thin and Crispy") == 0);

    /* Argument checks. */
    option_id = 777;
    CHECK(menu_add(NULL, &manager, &create, &option_id) ==
          RESULT_INVALID_ARGUMENT);
    CHECK(menu_add(&state, NULL, &create, &option_id) ==
          RESULT_INVALID_ARGUMENT);
    CHECK(menu_add(&state, &manager, NULL, &option_id) ==
          RESULT_INVALID_ARGUMENT);
    CHECK(menu_add(&state, &manager, &create, NULL) == RESULT_INVALID_ARGUMENT);
    CHECK(option_id == 777);

    /* Permission checks. */
    CHECK(menu_add(&state, &customer, &create, &option_id) ==
          RESULT_PERMISSION_DENIED);
    CHECK(menu_add(&state, &logged_out, &create, &option_id) ==
          RESULT_PERMISSION_DENIED);
    CHECK(menu_add(&state, &fake_manager, &create, &option_id) ==
          RESULT_PERMISSION_DENIED);
    CHECK(option_id == 777);
    CHECK(menu_get_revision(&state, &revision) == RESULT_OK);
    CHECK(revision == 4);

    /* Business input checks. */
    create = make_create((MenuCategory)99, "Invalid", 100);
    CHECK(menu_add(&state, &manager, &create, &option_id) ==
          RESULT_INVALID_INPUT);
    create = make_create(MENU_TOPPING, "", 100);
    CHECK(menu_add(&state, &manager, &create, &option_id) ==
          RESULT_INVALID_INPUT);
    create = make_create(MENU_TOPPING, "Bad\nName", 100);
    CHECK(menu_add(&state, &manager, &create, &option_id) ==
          RESULT_INVALID_INPUT);
    create = make_create(MENU_TOPPING, "Negative", -1);
    CHECK(menu_add(&state, &manager, &create, &option_id) ==
          RESULT_INVALID_INPUT);

    memset(long_name, 'x', sizeof(long_name));
    long_name[PIZZA_NAME_CAPACITY] = '\0';
    create = make_create(MENU_TOPPING, long_name, 100);
    CHECK(menu_add(&state, &manager, &create, &option_id) ==
          RESULT_INVALID_INPUT);
    long_name[PIZZA_NAME_CAPACITY - 1] = '\0';
    CHECK(menu_add(&state, &manager, &create, &option_id) == RESULT_OK);
    CHECK(option_id == 4);
    CHECK(menu_get_revision(&state, &revision) == RESULT_OK);
    CHECK(revision == 5);

    test_state_dispose(&state);
    return 0;
}

static int test_update_and_availability(void)
{
    AppState state;
    MenuOptionCreate create;
    MenuOptionUpdate update;
    MenuOption option;
    MenuOptionId option_id = 0;
    uint64_t revision = 0;

    test_state_init(&state);
    create = make_create(MENU_CRUST, "Thin and Crispy", 1000);
    CHECK(menu_add(&state, &manager, &create, &option_id) == RESULT_OK);
    CHECK(option_id == 1);

    update = make_update("Hand Tossed", 1200);
    CHECK(menu_update(&state, &manager, 1, &update) == RESULT_OK);
    CHECK(menu_get(&state, 1, &option) == RESULT_OK);
    CHECK(option.option_id == 1);
    CHECK(option.category == MENU_CRUST);
    CHECK(option.price_cents == 1200);
    CHECK(strcmp(option.name, "Hand Tossed") == 0);
    CHECK(menu_get_revision(&state, &revision) == RESULT_OK);
    CHECK(revision == 3);

    /* Re-saving identical values is still a successful write. */
    CHECK(menu_update(&state, &manager, 1, &update) == RESULT_OK);
    CHECK(menu_get_revision(&state, &revision) == RESULT_OK);
    CHECK(revision == 4);

    CHECK(menu_update(&state, &manager, 0, &update) == RESULT_INVALID_INPUT);
    CHECK(menu_update(&state, &manager, 99, &update) == RESULT_NOT_FOUND);
    update = make_update("", 100);
    CHECK(menu_update(&state, &manager, 1, &update) == RESULT_INVALID_INPUT);
    update = make_update("Valid", -1);
    CHECK(menu_update(&state, &manager, 1, &update) == RESULT_INVALID_INPUT);
    CHECK(menu_update(&state, &customer, 1, &update) ==
          RESULT_PERMISSION_DENIED);
    CHECK(menu_update(NULL, &manager, 1, &update) == RESULT_INVALID_ARGUMENT);
    CHECK(menu_update(&state, NULL, 1, &update) == RESULT_INVALID_ARGUMENT);
    CHECK(menu_update(&state, &manager, 1, NULL) == RESULT_INVALID_ARGUMENT);

    /* Availability toggles keep the revision moving in both directions. */
    CHECK(menu_set_available(&state, &manager, 1, false) == RESULT_OK);
    CHECK(menu_get(&state, 1, &option) == RESULT_OK);
    CHECK(!option.available);
    CHECK(menu_get_revision(&state, &revision) == RESULT_OK);
    CHECK(revision == 5);
    CHECK(menu_set_available(&state, &manager, 1, false) == RESULT_OK);
    CHECK(menu_get_revision(&state, &revision) == RESULT_OK);
    CHECK(revision == 6);
    CHECK(menu_set_available(&state, &manager, 1, true) == RESULT_OK);
    CHECK(menu_get(&state, 1, &option) == RESULT_OK);
    CHECK(option.available);
    CHECK(menu_set_available(&state, &manager, 0, true) ==
          RESULT_INVALID_INPUT);
    CHECK(menu_set_available(&state, &manager, 99, true) == RESULT_NOT_FOUND);
    CHECK(menu_set_available(&state, &customer, 1, true) ==
          RESULT_PERMISSION_DENIED);
    CHECK(menu_set_available(NULL, &manager, 1, true) ==
          RESULT_INVALID_ARGUMENT);
    CHECK(menu_set_available(&state, NULL, 1, true) ==
          RESULT_INVALID_ARGUMENT);

    test_state_dispose(&state);
    return 0;
}

static int test_failed_commit(void)
{
    AppState state;
    MenuOptionCreate create;
    MenuOptionId option_id = 777;
    MenuOption option;
    uint64_t revision = 0;
    size_t count = 0;

    test_state_init(&state);
    create = make_create(MENU_TOPPING, "Hawaiian", 400);
    test_state_fail_next_commit(RESULT_IO_ERROR);
    CHECK(menu_add(&state, &manager, &create, &option_id) == RESULT_IO_ERROR);
    CHECK(option_id == 777);
    CHECK(menu_get_revision(&state, &revision) == RESULT_OK);
    CHECK(revision == 1);
    CHECK(menu_list(&state, MENU_TOPPING, true, NULL, 0, &count) == RESULT_OK);
    CHECK(count == 0);

    /* A failed write leaves no candidate behind, so the next write works. */
    CHECK(menu_add(&state, &manager, &create, &option_id) == RESULT_OK);
    CHECK(option_id == 1);

    test_state_fail_next_commit(RESULT_IO_ERROR);
    {
        MenuOptionUpdate update = make_update("Renamed", 500);

        CHECK(menu_update(&state, &manager, 1, &update) == RESULT_IO_ERROR);
        CHECK(menu_get(&state, 1, &option) == RESULT_OK);
        CHECK(strcmp(option.name, "Hawaiian") == 0);
        CHECK(option.price_cents == 400);
        test_state_fail_next_commit(RESULT_IO_ERROR);
        CHECK(menu_set_available(&state, &manager, 1, false) ==
              RESULT_IO_ERROR);
        CHECK(menu_get(&state, 1, &option) == RESULT_OK);
        CHECK(option.available);
    }

    test_state_dispose(&state);
    return 0;
}

static int test_overflow_and_corruption(void)
{
    AppState state;
    MenuOptionCreate create = make_create(MENU_CRUST, "Crust", 100);
    MenuOptionId option_id = 777;
    uint64_t revision = 0;

    test_state_init(&state);
    CHECK(menu_add(&state, &manager, &create, &option_id) == RESULT_OK);

    /* Revision counter overflow fails the whole write. */
    test_state_set_counters(&state, 10, UINT64_MAX);
    option_id = 777;
    CHECK(menu_add(&state, &manager, &create, &option_id) == RESULT_OVERFLOW);
    CHECK(option_id == 777);
    CHECK(menu_get_revision(&state, &revision) == RESULT_OK);
    CHECK(revision == UINT64_MAX);
    CHECK(menu_set_available(&state, &manager, 1, false) == RESULT_OVERFLOW);
    {
        MenuOptionUpdate update = make_update("Crust", 200);

        CHECK(menu_update(&state, &manager, 1, &update) == RESULT_OVERFLOW);
    }

    /* Option ID counter overflow fails before an unrepresentable next ID. */
    test_state_set_counters(&state, UINT64_MAX, 5);
    CHECK(menu_add(&state, &manager, &create, &option_id) == RESULT_OVERFLOW);

    /* Corrupt counters are reported, not repaired or overwritten. */
    test_state_set_counters(&state, 10, 0);
    CHECK(menu_add(&state, &manager, &create, &option_id) == RESULT_INVALID_DATA);
    CHECK(menu_get_revision(&state, &revision) == RESULT_INVALID_DATA);
    test_state_set_counters(&state, 0, 5);
    CHECK(menu_add(&state, &manager, &create, &option_id) == RESULT_INVALID_DATA);
    {
        MenuOptionUpdate update = make_update("Crust", 200);

        CHECK(menu_update(&state, &manager, 1, &update) == RESULT_INVALID_DATA);
    }
    CHECK(menu_set_available(&state, &manager, 1, false) == RESULT_INVALID_DATA);

    test_state_dispose(&state);
    return 0;
}

static int test_list_sorting_and_capacity(void)
{
    AppState state;
    MenuOption buffer[4];
    MenuOption untouched[4];
    size_t count = 0;
    size_t i;

    test_state_init(&state);
    CHECK(test_state_append(&state, 30, MENU_CRUST, "Crust C", 100, true) ==
          RESULT_OK);
    CHECK(test_state_append(&state, 10, MENU_CRUST, "Crust A", 100, true) ==
          RESULT_OK);
    CHECK(test_state_append(&state, 20, MENU_CRUST, "Crust B", 100, true) ==
          RESULT_OK);
    CHECK(test_state_append(&state, 40, MENU_SIZE, "Size A", 100, true) ==
          RESULT_OK);
    CHECK(test_state_append(&state, 50, MENU_TOPPING, "Topping A", 100,
                            false) == RESULT_OK);
    test_state_set_counters(&state, 60, 9);

    CHECK(menu_list(&state, MENU_CRUST, false, buffer, 4, &count) == RESULT_OK);
    CHECK(count == 3);
    CHECK(buffer[0].option_id == 10);
    CHECK(buffer[1].option_id == 20);
    CHECK(buffer[2].option_id == 30);

    CHECK(menu_list(&state, MENU_CRUST, false, NULL, 0, &count) == RESULT_OK);
    CHECK(count == 3);

    for (i = 0; i < 4; ++i) {
        memset(&untouched[i], 0, sizeof(untouched[i]));
        untouched[i].option_id = 999;
        buffer[i] = untouched[i];
    }
    CHECK(menu_list(&state, MENU_CRUST, false, buffer, 2, &count) ==
          RESULT_BUFFER_TOO_SMALL);
    CHECK(count == 3);
    for (i = 0; i < 4; ++i) {
        CHECK(memcmp(&buffer[i], &untouched[i], sizeof(buffer[i])) == 0);
    }

    CHECK(menu_list(&state, MENU_TOPPING, false, buffer, 4, &count) ==
          RESULT_OK);
    CHECK(count == 0);
    CHECK(menu_list(&state, MENU_TOPPING, true, buffer, 4, &count) ==
          RESULT_OK);
    CHECK(count == 1);
    CHECK(buffer[0].option_id == 50);
    CHECK(!buffer[0].available);

    CHECK(menu_list(&state, MENU_SIZE, false, buffer, 0, &count) ==
          RESULT_BUFFER_TOO_SMALL);
    CHECK(count == 1);

    test_state_dispose(&state);
    return 0;
}

int main(void)
{
    CHECK(test_reads_and_revision() == 0);
    CHECK(test_add() == 0);
    CHECK(test_update_and_availability() == 0);
    CHECK(test_failed_commit() == 0);
    CHECK(test_overflow_and_corruption() == 0);
    CHECK(test_list_sorting_and_capacity() == 0);
    puts("menu_api: reads, writes, permissions, durability, overflow and list "
         "contract passed");
    return 0;
}
