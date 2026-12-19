#include "encryption.h"
#include "redis/redis.h"
#include "redis/redis_session.h"
#include "redis/redis_verifycode.h"
#include "redis/verifycode_key.h"

#include <assert.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

static redisReply ok = {.type = REDIS_REPLY_STATUS, .str = "OK", .len = 2};
static redisReply error = {.type = REDIS_REPLY_ERROR, .str = "ERR", .len = 3};
static redisReply unexpected = {.type = REDIS_REPLY_STATUS, .str = "QUEUED", .len = 6};
static redisReply zero = {.type = REDIS_REPLY_INTEGER, .integer = 0};
static redisReply one = {.type = REDIS_REPLY_INTEGER, .integer = 1};
static redisReply two = {.type = REDIS_REPLY_INTEGER, .integer = 2};

static redisReply* exists_reply;
static redisReply* command_reply;
static const char* expected_command;
static const char* expected_key;

char* encrypt(const char* plaintext)
{
    assert(plaintext);
    return strdup("test-session");
}

redisReply* redis_command(const char* format, ...)
{
    if (strcmp(format, "EXISTS %s") == 0)
        return exists_reply;

    if (expected_key)
    {
        va_list args;
        va_start(args, format);
        const char* key = va_arg(args, char*);
        va_end(args);

        assert(strcmp(key, expected_key) == 0);
        expected_key = NULL;
    }

    assert(expected_command && strcmp(format, expected_command) == 0);
    expected_command = NULL;

    return command_reply;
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
    command_reply = write;

    if (exists == &zero)
        expected_command = "SET %s %s EX %d";
    else if (exists == &one)
        expected_command = "EXPIRE %s %d";
    else
        expected_command = NULL;

    char* id = redis_session_create(&session);
    assert(!expected_command);
    assert((id != NULL) == success);
    free(id);
}

static void check_code(redisReply* write, int success)
{
    expected_command = "SETEX %s %d %s";
    command_reply = write;

    int result = redis_verifycode_create("test@example.invalid", 123456);
    assert(!expected_command);
    assert((result == 0) == success);
}

static void check_verifycode_keys(void)
{
    char email[256];
    memset(email, 'a', sizeof(email));
    email[64] = '@';
    email[128] = '.';
    email[192] = '.';
    email[254] = '\0';

    char expected[266] = "verifycode:";
    memcpy(expected + sizeof("verifycode:") - 1, email, strlen(email) + 1);

    char short_key[265];
    size_t length = redis_verifycode_key(short_key, sizeof(short_key), email);
    assert(length == 0);

    expected_key = expected;
    expected_command = "SETEX %s %d %s";
    command_reply = &ok;
    int result = redis_verifycode_create(email, 123456);
    assert(result == 0 && !expected_key && !expected_command);

    redisReply value = {.type = REDIS_REPLY_STRING, .str = "123456", .len = 6};
    expected_key = expected;
    expected_command = "GET %s";
    command_reply = &value;
    int code = 0;
    bool found = redis_verifycode_get(email, &code);
    assert(found && code == 123456 && !expected_key && !expected_command);
    command_reply = NULL;

    email[254] = 'a';
    email[255] = '\0';
    const char* invalid[] = {NULL, "", email};
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++)
    {
        result = redis_verifycode_create(invalid[i], 123456);
        found = redis_verifycode_get(invalid[i], &code);
        assert(result != 0 && !found);
    }
}

int main(void)
{
    check_verifycode_keys();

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
