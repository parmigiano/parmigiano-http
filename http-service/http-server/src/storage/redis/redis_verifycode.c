#include "redis/redis.h"
#include "redis/redis_verifycode.h"
#include "redis/verifycode_key.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int redis_verifycode_create(const char* email, int code)
{
    char key[REDIS_VERIFYCODE_KEY_SIZE];
    if (!redis_verifycode_key(key, sizeof(key), email))
        return 1;

    char val[64];
    snprintf(val, sizeof(val), "%d", code);

    redisReply* reply = redis_command("SETEX %s %d %s", key, REDIS_VERIFYCODE_TTL, val);
    int saved = redis_reply_is_ok(reply);
    if (reply)
        freeReplyObject(reply);

    return saved ? 0 : 1;
}

bool redis_verifycode_get(const char* email, int* out_code)
{
    char key[REDIS_VERIFYCODE_KEY_SIZE];
    if (!out_code || !redis_verifycode_key(key, sizeof(key), email))
        return false;

    redisReply* r = redis_command("GET %s", key);
    if (!r)
        return false;

    bool exists = false;
    if (r->type == REDIS_REPLY_STRING)
    {
        *out_code = atoi(r->str);
        exists = true;
    }

    freeReplyObject(r);

    return exists;
}
