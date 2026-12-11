#ifndef PIZZA_CREDENTIAL_H
#define PIZZA_CREDENTIAL_H
#include "result.h"
#include <stdint.h>
#include <stddef.h>
#define CREDENTIAL_ITERATIONS UINT32_C(600000)
/* Persistent password verifier with a per-record salt. */
typedef struct {
    uint32_t iterations;
    unsigned char salt[16];
    unsigned char digest[32];
} Credential;
Result credential_create(const char *password, Credential *out);
Result credential_verify(const char *password, const Credential *record);
void credential_wipe(void *data, size_t size);
#endif
