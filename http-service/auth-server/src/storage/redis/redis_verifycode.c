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

int redis_verifycode_consume(const char* email, int code, int* out_ttl)
{
    static const char script[] = "local v = redis.call('GET', KEYS[1]) "
                                 "if not v then return {0, 0} end "
                                 "if v ~= ARGV[1] then return {0, 0} end "
                                 "local ttl = redis.call('TTL', KEYS[1]) "
                                 "redis.call('DEL', KEYS[1]) "
                                 "return {1, ttl}";

    if (out_ttl)
        *out_ttl = 0;

    char key[REDIS_VERIFYCODE_KEY_SIZE];
    size_t key_len = redis_verifycode_key(key, sizeof(key), email);
    if (!key_len)
        return -1;

    char code_buf[32];
    snprintf(code_buf, sizeof(code_buf), "%d", code);

    const char* argv[] = {"EVAL", script, "1", key, code_buf};
    size_t argvlen[] = {4, sizeof(script) - 1, 1, key_len, strlen(code_buf)};

    redisReply* reply = redis_command_argv(5, argv, argvlen);

    if (!reply || reply->type != REDIS_REPLY_ARRAY || reply->elements < 2 || !reply->element[0] || reply->element[0]->type != REDIS_REPLY_INTEGER)
    {
        if (reply)
            freeReplyObject(reply);
        return -1;
    }

    long long status = reply->element[0]->integer;
    if (status == 1 && out_ttl && reply->element[1] && reply->element[1]->type == REDIS_REPLY_INTEGER)
        *out_ttl = (int)reply->element[1]->integer;

    freeReplyObject(reply);

    if (status == 1)
        return 1;
    if (status == 0)
        return 0;
    return -1;
}

int redis_verifycode_restore(const char* email, int code, int ttl_seconds)
{
    if (ttl_seconds <= 0)
        return -1;

    char key[REDIS_VERIFYCODE_KEY_SIZE];
    size_t key_len = redis_verifycode_key(key, sizeof(key), email);
    if (!key_len)
        return -1;

    char val[64];
    char ttl_buf[16];
    snprintf(val, sizeof(val), "%d", code);
    snprintf(ttl_buf, sizeof(ttl_buf), "%d", ttl_seconds);

    const char* argv[] = {"SET", key, val, "EX", ttl_buf, "NX"};
    size_t argvlen[] = {3, key_len, strlen(val), 2, strlen(ttl_buf), 2};
    redisReply* reply = redis_command_argv(6, argv, argvlen);

    if (!reply || reply->type == REDIS_REPLY_ERROR)
    {
        if (reply)
            freeReplyObject(reply);
        return -1;
    }

    freeReplyObject(reply);
    return 0;
}
