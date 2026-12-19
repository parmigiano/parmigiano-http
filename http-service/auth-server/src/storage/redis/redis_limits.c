#include "redis/redis.h"

#include "redis/redis_limits.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define EMAIL_LIMIT_KEY_SIZE (254 + sizeof("user::requests:YYYYMMDD"))

static int email_limit_key(const char* email, char* key, size_t key_len, int* seconds_left)
{
    time_t t = time(NULL);
    struct tm tm;
    if (!localtime_r(&t, &tm))
        return 0;

    char date[16];
    if (!strftime(date, sizeof(date), "%Y%m%d", &tm))
        return 0;

    int length = snprintf(key, key_len, "user:%s:requests:%s", email, date);
    if (length < 0 || (size_t)length >= key_len)
        return 0;

    if (seconds_left)
        *seconds_left = 24 * 60 * 60 - (tm.tm_hour * 3600 + tm.tm_min * 60 + tm.tm_sec);

    return 1;
}

int redis_check_limit_email(const char* email, int max_per_day)
{
    char key[EMAIL_LIMIT_KEY_SIZE];
    if (!email || !email_limit_key(email, key, sizeof(key), NULL))
        return -1;

    redisReply* reply = redis_command("GET %s", key);
    if (!reply)
        return -1;

    int allowed = -1;
    if (reply->type == REDIS_REPLY_NIL)
    {
        allowed = 1;
    }
    else if (reply->type == REDIS_REPLY_STRING && reply->str)
    {
        char* end = NULL;
        errno = 0;
        long count = strtol(reply->str, &end, 10);

        if (!errno && end != reply->str && *end == '\0' && count >= 0)
            allowed = count < max_per_day;
    }

    freeReplyObject(reply);

    return allowed;
}

int redis_increment_limit_email(const char* email)
{
    char key[EMAIL_LIMIT_KEY_SIZE];
    int seconds_left = 0;
    if (!email || !email_limit_key(email, key, sizeof(key), &seconds_left))
        return 0;

    redisReply* reply = redis_command("INCR %s", key);
    if (!reply)
        return 0;

    int incremented = reply->type == REDIS_REPLY_INTEGER && reply->integer > 0;
    freeReplyObject(reply);

    if (!incremented)
        return 0;

    if (seconds_left < 1)
        seconds_left = 1;

    reply = redis_command("EXPIRE %s %d", key, seconds_left);
    if (!reply)
        return 0;

    int expires = reply->type == REDIS_REPLY_INTEGER && reply->integer == 1;
    freeReplyObject(reply);

    return expires;
}
