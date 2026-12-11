#include "credential.h"
#include <limits.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#else
#include <openssl/evp.h>
#include <openssl/rand.h>
#endif

void credential_wipe(void *data, size_t size)
{
    /* Volatile writes keep the wipe from being optimized away. */
    volatile unsigned char *bytes = data;
    while (size-- != 0) *bytes++ = 0;
}

/* Both platforms derive the same PBKDF2-HMAC-SHA256 verifier. */
static Result derive(const char *password, const Credential *record,
                     unsigned char digest[32])
{
    size_t length = strlen(password);
    if (length > INT_MAX || record->iterations != CREDENTIAL_ITERATIONS)
        return RESULT_INVALID_DATA;
#ifdef _WIN32
    BCRYPT_ALG_HANDLE algorithm = NULL;
    NTSTATUS status = BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM,
                                                  NULL, BCRYPT_ALG_HANDLE_HMAC_FLAG);
    if (status < 0) return RESULT_IO_ERROR;
    status = BCryptDeriveKeyPBKDF2(algorithm, (PUCHAR)password, (ULONG)length,
                                  (PUCHAR)record->salt, sizeof(record->salt),
                                  record->iterations, digest, 32, 0);
    BCryptCloseAlgorithmProvider(algorithm, 0);
    return status < 0 ? RESULT_IO_ERROR : RESULT_OK;
#else
    return PKCS5_PBKDF2_HMAC(password, (int)length, record->salt,
                             sizeof(record->salt), (int)record->iterations,
                             EVP_sha256(), 32, digest) == 1
               ? RESULT_OK : RESULT_IO_ERROR;
#endif
}

Result credential_create(const char *password, Credential *out)
{
    Credential record = {0};
    Result result;
    if (password == NULL || out == NULL) return RESULT_INVALID_ARGUMENT;
    record.iterations = CREDENTIAL_ITERATIONS;
#ifdef _WIN32
    if (BCryptGenRandom(NULL, record.salt, sizeof(record.salt),
                        BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) return RESULT_IO_ERROR;
#else
    if (RAND_bytes(record.salt, sizeof(record.salt)) != 1) return RESULT_IO_ERROR;
#endif
    result = derive(password, &record, record.digest);
    if (result == RESULT_OK) *out = record;
    credential_wipe(&record, sizeof(record));
    return result;
}

Result credential_verify(const char *password, const Credential *record)
{
    unsigned char digest[32];
    unsigned int difference = 0;
    size_t i;
    Result result;
    if (password == NULL || record == NULL) return RESULT_INVALID_ARGUMENT;
    result = derive(password, record, digest);
    if (result != RESULT_OK) return result;
    /* Compare every byte before deciding whether the password matches. */
    for (i = 0; i < sizeof(digest); ++i) difference |= digest[i] ^ record->digest[i];
    credential_wipe(digest, sizeof(digest));
    return difference == 0 ? RESULT_OK : RESULT_AUTH_FAILED;
}
