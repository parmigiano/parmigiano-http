#include "redis/redis.h"
#include "redis/redis_verifycode.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char* verifycode_key(const char* key)
{
    char* buffer = malloc(strlen(key) + 12);
    if (!buffer)
        return NULL;

    sprintf(buffer, "verifycode:%s", key);
    return buffer;
}

int redis_verifycode_create(const char* email, int code)
{
    if (!email)
        return 1;

    char* key = verifycode_key(email);
    if (!key)
        return 1;

    char val[64];
    snprintf(val, sizeof(val), "%d", code);

    redisReply* reply = redis_command("SETEX %s %d %s", key, REDIS_VERIFYCODE_TTL, val);
    free(key);

    int saved = redis_reply_is_ok(reply);
    if (reply)
        freeReplyObject(reply);

    return saved ? 0 : 1;
}

bool redis_verifycode_get(const char* email, int* out_code)
{
    if (!email || !out_code)
        return false;

    char* key = verifycode_key(email);
    if (!key)
        return false;

    redisReply* r = redis_command("GET %s", key);
    if (!r)
    {
        free(key);
        return false;
    }

    bool exists = false;
    if (r->type == REDIS_REPLY_STRING)
    {
        *out_code = atoi(r->str);
        exists = true;
    }

    freeReplyObject(r);
    free(key);

    return exists;
}
