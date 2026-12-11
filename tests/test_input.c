#include "input.h"
#include "test_support.h"
#include "app.h"

/* Count callbacks to detect malformed input that triggers an action. */
static int calls;
static int registration(void *context, FILE *input, FILE *output)
{
    (void)context; (void)input; (void)output; ++calls; return 0;
}

static void test_read_line_arguments(void)
{
    char buffer[5] = "old";
    FILE *stream = tmpfile();
    CHECK(stream != NULL && fputs("OK\n", stream) >= 0);
    rewind(stream);
    CHECK(input_read_line(NULL, buffer, sizeof(buffer)) == RESULT_INVALID_ARGUMENT);
    CHECK(buffer[0] == '\0');
    CHECK(input_read_line(stream, NULL, sizeof(buffer)) == RESULT_INVALID_ARGUMENT);
    strcpy(buffer, "old");
    CHECK(input_read_line(stream, buffer, 0) == RESULT_INVALID_ARGUMENT);
    CHECK(strcmp(buffer, "old") == 0); /* No byte may be written at capacity zero. */
    CHECK(input_read_line(stream, buffer, 1) == RESULT_INVALID_ARGUMENT);
    CHECK(input_read_line(stream, buffer, sizeof(buffer)) == RESULT_OK);
    CHECK(strcmp(buffer, "OK") == 0); /* Argument failures did not consume input. */
    strcpy(buffer, "old");
    CHECK(input_read_line(stream, buffer, sizeof(buffer)) == RESULT_END_OF_INPUT);
    CHECK(buffer[0] == '\0');
    CHECK(fclose(stream) == 0);
}

int main(void)
{
    uint64_t id = 9;
    Money amount = 9;
    char buffer[5];
    FILE *stream = tmpfile(), *output = tmpfile();
    const char embedded[] = {'3', '\0', 'x'};
    AppServices services = {0};
    test_read_line_arguments();
    CHECK(input_parse_u64("18446744073709551615", 0, UINT64_MAX, &id) == RESULT_OK && id == UINT64_MAX);
    CHECK(input_parse_u64("18446744073709551616", 0, UINT64_MAX, &id) == RESULT_OVERFLOW && id == UINT64_MAX);
    CHECK(input_parse_u64("-0", 0, UINT64_MAX, &id) == RESULT_INVALID_INPUT);
    CHECK(input_parse_u64("+1", 0, UINT64_MAX, &id) == RESULT_INVALID_INPUT);
    CHECK(input_parse_u64("  12\t", 1, 12, &id) == RESULT_OK && id == 12);
    CHECK(input_parse_money("92233720368547758.07", &amount) == RESULT_OK && amount == INT64_MAX);
    CHECK(input_parse_money("92233720368547758.08", &amount) == RESULT_OVERFLOW && amount == INT64_MAX);
    CHECK(input_parse_money("12.", &amount) == RESULT_INVALID_INPUT);
    CHECK(input_parse_money("12.345", &amount) == RESULT_INVALID_INPUT);
    CHECK(input_parse_money("-1", &amount) == RESULT_INVALID_INPUT);
    CHECK(input_parse_money(" 12.3 ", &amount) == RESULT_OK && amount == 1230);
    CHECK(stream != NULL && output != NULL);
    CHECK(fputs("1234\r\n12345\nOK\n", stream) >= 0);
    CHECK(fwrite(embedded, 1, sizeof(embedded), stream) == sizeof(embedded));
    rewind(stream);
    CHECK(input_read_line(stream, buffer, sizeof(buffer)) == RESULT_OK && strcmp(buffer, "1234") == 0);
    CHECK(input_read_line(stream, buffer, sizeof(buffer)) == RESULT_INVALID_INPUT && buffer[0] == 0);
    CHECK(input_read_line(stream, buffer, sizeof(buffer)) == RESULT_OK && strcmp(buffer, "OK") == 0);
    CHECK(input_read_line(stream, buffer, sizeof(buffer)) == RESULT_INVALID_INPUT && buffer[0] == 0);
    CHECK(input_read_line(stream, buffer, sizeof(buffer)) == RESULT_END_OF_INPUT);
    CHECK(fclose(stream) == 0);
    stream = tmpfile(); CHECK(stream != NULL);
    CHECK(fwrite(embedded, 1, sizeof(embedded), stream) == sizeof(embedded)); rewind(stream);
    services.register_customer = registration;
    CHECK(app_run(stream, output, &services) == 0 && calls == 0);
    CHECK(fclose(stream) == 0 && fclose(output) == 0);
    puts("input: boundaries, malformed lines and embedded NUL passed");
    return 0;
}
