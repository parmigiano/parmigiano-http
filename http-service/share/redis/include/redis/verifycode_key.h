#ifndef REDIS_VERIFYCODE_KEY_H
#define REDIS_VERIFYCODE_KEY_H

#include <string.h>

#define REDIS_VERIFYCODE_EMAIL_MAX 254
#define REDIS_VERIFYCODE_PREFIX "verifycode:"
#define REDIS_VERIFYCODE_KEY_SIZE (sizeof(REDIS_VERIFYCODE_PREFIX) + REDIS_VERIFYCODE_EMAIL_MAX)

/* Return the key length excluding the terminator, or zero on invalid input. */
static inline size_t redis_verifycode_key(char* key, size_t capacity, const char* email)
{
    if (!key || !email)
        return 0;

    size_t email_len = strnlen(email, REDIS_VERIFYCODE_EMAIL_MAX + 1);
    if (!email_len || email_len > REDIS_VERIFYCODE_EMAIL_MAX || capacity < sizeof(REDIS_VERIFYCODE_PREFIX) + email_len)
        return 0;

    size_t prefix_len = sizeof(REDIS_VERIFYCODE_PREFIX) - 1;
    memcpy(key, REDIS_VERIFYCODE_PREFIX, prefix_len);
    memcpy(key + prefix_len, email, email_len + 1);

    return prefix_len + email_len;
}

#endif
