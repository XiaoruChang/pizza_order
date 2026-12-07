#include "pricing.h"

#include "menu.h"

/* Prices are nonnegative int64_t cents. Adding two nonnegative values can only
 * overflow above INT64_MAX, so a single bounded check per addition is enough. */
static bool add_price(Money left, Money right, Money *out_total)
{
    if (left > INT64_MAX - right) {
        return false;
    }
    *out_total = left + right;
    return true;
}

/* Read one configured option and enforce its expected category and
 * availability. Negative stored prices mean corrupt state, never a free item. */
static Result load_option(const AppState *state, MenuOptionId option_id,
                          MenuCategory expected_category, Money *out_price)
{
    MenuOption option;
    Result result;

    if (option_id == 0) {
        return RESULT_INVALID_INPUT;
    }
    result = menu_get(state, option_id, &option);
    if (result != RESULT_OK) {
        return result;
    }
    if (option.category != expected_category) {
        return RESULT_INVALID_INPUT;
    }
    if (!option.available) {
        return RESULT_OPTION_UNAVAILABLE;
    }
    if (option.price_cents < 0) {
        return RESULT_INVALID_DATA;
    }
    *out_price = option.price_cents;
    return RESULT_OK;
}

Result pricing_quote(const AppState *state, const PizzaConfig *config,
                      uint32_t quantity, PriceQuote *out_quote)
{
    Money crust_price;
    Money size_price;
    Money topping_price;
    Money unit_price;
    Money subtotal;
    uint64_t revision;
    Result result;

    if (state == NULL || config == NULL || out_quote == NULL) {
        return RESULT_INVALID_ARGUMENT;
    }
    if (quantity > (uint32_t)PIZZA_MAX_LINE_QUANTITY) return RESULT_CAPACITY_EXCEEDED;
    if (quantity == 0) {
        return RESULT_INVALID_INPUT;
    }
    result = load_option(state, config->crust_id, MENU_CRUST, &crust_price);
    if (result != RESULT_OK) {
        return result;
    }
    result = load_option(state, config->size_id, MENU_SIZE, &size_price);
    if (result != RESULT_OK) {
        return result;
    }
    result = load_option(state, config->topping_id, MENU_TOPPING,
                         &topping_price);
    if (result != RESULT_OK) {
        return result;
    }
    /* Quote against the revision the caller will later confirm. A zero or
     * corrupt revision is rejected instead of being quoted as current. */
    result = menu_get_revision(state, &revision);
    if (result != RESULT_OK) {
        return result;
    }
    if (!add_price(crust_price, size_price, &unit_price) ||
        !add_price(unit_price, topping_price, &unit_price)) {
        return RESULT_OVERFLOW;
    }
    if (unit_price > 0 &&
        (Money)quantity > INT64_MAX / unit_price) {
        return RESULT_OVERFLOW;
    }
    subtotal = unit_price * (Money)quantity;

    /* Every value is published only after all checks passed. */
    out_quote->menu_revision = revision;
    out_quote->unit_price_cents = unit_price;
    out_quote->subtotal_cents = subtotal;
    return RESULT_OK;
}
