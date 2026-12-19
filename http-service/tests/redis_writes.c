#include "encryption.h"
#include "redis/redis.h"
#include "redis/redis_session.h"
#include "redis/redis_verifycode.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

static redisReply ok = {.type = REDIS_REPLY_STATUS, .str = "OK", .len = 2};
static redisReply error = {.type = REDIS_REPLY_ERROR, .str = "ERR", .len = 3};
static redisReply unexpected = {.type = REDIS_REPLY_STATUS, .str = "QUEUED", .len = 6};
static redisReply zero = {.type = REDIS_REPLY_INTEGER, .integer = 0};
static redisReply one = {.type = REDIS_REPLY_INTEGER, .integer = 1};
static redisReply two = {.type = REDIS_REPLY_INTEGER, .integer = 2};

static redisReply* exists_reply;
static redisReply* write_reply;
static const char* expected_write;

char* encrypt(const char* plaintext)
{
    assert(plaintext);
    return strdup("test-session");
}

redisReply* redis_command(const char* format, ...)
{
    if (strcmp(format, "EXISTS %s") == 0)
        return exists_reply;

    assert(expected_write && strcmp(format, expected_write) == 0);
    expected_write = NULL;

    return write_reply;
}

redisReply* redis_command_argv(int argc, const char** argv, const size_t* argvlen)
{
    (void)argc;
    (void)argv;
    (void)argvlen;
    abort();
}

void freeReplyObject(void* reply)
{
    /* The test owns all replies. */
    assert(reply);
}

static void check_session(redisReply* exists, redisReply* write, int success)
{
    session_t session = {.user_uid = 42, .expires_at = 1234567890};
    exists_reply = exists;
    write_reply = write;

    if (exists == &zero)
        expected_write = "SET %s %s EX %d";
    else if (exists == &one)
        expected_write = "EXPIRE %s %d";
    else
        expected_write = NULL;

    char* id = redis_session_create(&session);
    assert(!expected_write);
    assert((id != NULL) == success);
    free(id);
}

static void check_code(redisReply* write, int success)
{
    expected_write = "SETEX %s %d %s";
    write_reply = write;

    int result = redis_verifycode_create("test@example.invalid", 123456);
    assert(!expected_write);
    assert((result == 0) == success);
}

int main(void)
{
    check_session(&zero, &ok, 1);
    check_session(&one, &one, 1);
    check_code(&ok, 1);

    check_session(NULL, NULL, 0);
    check_session(&error, NULL, 0);
    check_session(&ok, NULL, 0);
    check_session(&two, NULL, 0);

    check_session(&one, NULL, 0);
    check_session(&one, &error, 0);
    check_session(&one, &zero, 0);
    check_session(&one, &ok, 0);

    redisReply* failures[] = {NULL, &error, &unexpected, &one};
    for (size_t i = 0; i < sizeof(failures) / sizeof(failures[0]); i++)
    {
        check_session(&zero, failures[i], 0);
        check_code(failures[i], 0);
    }

    return 0;
}
