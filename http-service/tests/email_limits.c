#include "redis/redis.h"
#include "redis/redis_limits.h"

#include <assert.h>
#include <string.h>

static const char* email = "test@example.invalid";
static redisReply* first_reply;
static redisReply* expire_reply;
static int commands;

redisReply* redis_command(const char* format, ...)
{
    commands++;

    if (commands == 1)
    {
        assert(strcmp(format, "GET %s") == 0 || strcmp(format, "INCR %s") == 0);
        return first_reply;
    }

    assert(commands == 2 && strcmp(format, "EXPIRE %s %d") == 0);
    return expire_reply;
}

void freeReplyObject(void* reply)
{
    assert(reply);
}

static void check_limit(const char* address, redisReply* reply, int expected)
{
    commands = 0;
    first_reply = reply;

    int result = redis_check_limit_email(address, 5);
    assert(result == expected);
    assert(commands == 1);
}

static void check_increment(redisReply* increment, redisReply* expire, int expected_commands, int expected)
{
    commands = 0;
    first_reply = increment;
    expire_reply = expire;

    int result = redis_increment_limit_email(email);
    assert(result == expected);
    assert(commands == expected_commands);
}

int main(void)
{
    redisReply missing = {.type = REDIS_REPLY_NIL};
    redisReply error = {.type = REDIS_REPLY_ERROR, .str = "ERR", .len = 3};
    redisReply below = {.type = REDIS_REPLY_STRING, .str = "4", .len = 1};
    redisReply full = {.type = REDIS_REPLY_STRING, .str = "5", .len = 1};
    redisReply invalid = {.type = REDIS_REPLY_STRING, .str = "1x", .len = 2};
    redisReply one = {.type = REDIS_REPLY_INTEGER, .integer = 1};
    redisReply zero = {.type = REDIS_REPLY_INTEGER, .integer = 0};

    check_limit(email, &missing, 1);
    check_limit(email, &below, 1);
    check_limit(email, &full, 0);
    check_limit(email, NULL, -1);
    check_limit(email, &error, -1);
    check_limit(email, &invalid, -1);

    const char* long_email = "a-long-local-part-for-checking-the-daily-email-limit"
                             "@a-long-subdomain-for-the-email-limit-test.example.invalid";
    check_limit(long_email, &missing, 1);

    check_increment(&one, &one, 2, 1);
    check_increment(NULL, NULL, 1, 0);
    check_increment(&error, NULL, 1, 0);
    check_increment(&one, NULL, 2, 0);
    check_increment(&one, &error, 2, 0);
    check_increment(&one, &zero, 2, 0);

    return 0;
}
