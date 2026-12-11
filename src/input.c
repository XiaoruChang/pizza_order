#include "input.h"
#include <stdbool.h>

static bool space_byte(char ch)
{
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '\v' || ch == '\f';
}

Result input_read_line(FILE *input, char *buffer, size_t capacity)
{
    size_t length = 0;
    int ch, last = 0;
    bool invalid = false;
    if (buffer != NULL && capacity > 0) buffer[0] = '\0';
    if (input == NULL || buffer == NULL || capacity < 2) return RESULT_INVALID_ARGUMENT;
    /* Drain the whole line so rejected input cannot reach the next prompt. */
    while ((ch = fgetc(input)) != EOF && ch != '\n') {
        if (ch == 0) invalid = true;
        if (length < capacity - 1) buffer[length] = (char)ch;
        if (length <= capacity) ++length;
        last = ch;
    }
    if (ferror(input)) { buffer[0] = '\0'; return RESULT_IO_ERROR; }
    if (ch == EOF && length == 0) return RESULT_END_OF_INPUT;
    if (ch == '\n' && last == '\r') --length;
    if (invalid || length >= capacity) { buffer[0] = '\0'; return RESULT_INVALID_INPUT; }
    buffer[length] = '\0';
    return RESULT_OK;
}

Result input_parse_u64(const char *text, uint64_t minimum, uint64_t maximum,
                        uint64_t *out_value)
{
    uint64_t value = 0;
    if (text == NULL || out_value == NULL || minimum > maximum) return RESULT_INVALID_ARGUMENT;
    while (space_byte(*text)) ++text;
    if (*text < '0' || *text > '9') return RESULT_INVALID_INPUT;
    do {
        unsigned int digit = (unsigned int)(*text++ - '0');
        if (value > (UINT64_MAX - digit) / 10) return RESULT_OVERFLOW;
        value = value * 10 + digit;
    } while (*text >= '0' && *text <= '9');
    while (space_byte(*text)) ++text;
    if (*text != '\0' || value < minimum || value > maximum) return RESULT_INVALID_INPUT;
    *out_value = value;
    return RESULT_OK;
}

Result input_parse_money(const char *text, Money *out_cents)
{
    uint64_t whole = 0, fraction = 0;
    if (text == NULL || out_cents == NULL) return RESULT_INVALID_ARGUMENT;
    while (space_byte(*text)) ++text;
    if (*text < '0' || *text > '9') return RESULT_INVALID_INPUT;
    do {
        unsigned int digit = (unsigned int)(*text++ - '0');
        if (whole > ((uint64_t)INT64_MAX / 100 - digit) / 10) return RESULT_OVERFLOW;
        whole = whole * 10 + digit;
    } while (*text >= '0' && *text <= '9');
    /* Parse the decimal fraction directly in cents to avoid rounding. */
    if (*text == '.') {
        ++text;
        if (*text < '0' || *text > '9') return RESULT_INVALID_INPUT;
        fraction = (unsigned int)(*text++ - '0') * 10;
        if (*text >= '0' && *text <= '9') fraction += (unsigned int)(*text++ - '0');
    }
    while (space_byte(*text)) ++text;
    if (*text != '\0') return RESULT_INVALID_INPUT;
    if (whole > ((uint64_t)INT64_MAX - fraction) / 100) return RESULT_OVERFLOW;
    *out_cents = (Money)(whole * 100 + fraction);
    return RESULT_OK;
}
