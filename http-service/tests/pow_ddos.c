#include "middlewarex.h"
#include "logger.h"
#include "redis/redis.h"

#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <openssl/rand.h>
#include <openssl/sha.h>

static int warnings;
static int random_error;
static int hash_error;
static int redis_error;
static size_t hash_input_len;
static unsigned char digest[SHA256_DIGEST_LENGTH];
static char stored_key[96];

void logger_warn(const char* fmt, ...)
{
    (void)fmt;
    warnings++;
}

const char* cHTTPX_HeaderGet(chttpx_request_t* req, const char* name)
{
    if (strcmp(name, "X-Debug") == 0)
        return req->debug;
    if (strcmp(name, "Pow-Challenge") == 0)
        return req->challenge;

    assert(strcmp(name, "Pow-Nonce") == 0);
    return req->nonce;
}

int cHTTPX_JsonString(chttpx_json_t* obj, const char* name, const char* value)
{
    assert(strcmp(name, "challenge") == 0);
    assert(strlen(value) == 32 && strspn(value, "0123456789abcdef") == 32);
    memcpy(obj->challenge, value, 33);
    return 0;
}

int cHTTPX_JsonNumber(chttpx_json_t* obj, const char* name, int value)
{
    assert(strcmp(name, "difficulty") == 0);
    obj->difficulty = value;
    return 0;
}

int RAND_bytes(unsigned char* buf, int num)
{
    static unsigned char seed;
    if (random_error)
        return 0;

    memset(buf, ++seed, (size_t)num);
    return 1;
}

unsigned char* SHA256(const unsigned char* input, size_t length, unsigned char* output)
{
    assert(strlen((const char*)input) == length);
    hash_input_len = length;
    if (hash_error)
        return NULL;

    return memcpy(output, digest, sizeof(digest));
}

redisReply* redis_command(const char* format, ...)
{
    static redisReply ok = {.type = REDIS_REPLY_STATUS, .str = "OK", .len = 2};
    static redisReply error = {.type = REDIS_REPLY_ERROR};
    static redisReply deleted = {.type = REDIS_REPLY_INTEGER};

    if (redis_error)
        return &error;

    char command[160];
    va_list args;
    va_start(args, format);
    int length = vsnprintf(command, sizeof(command), format, args);
    va_end(args);
    assert(length > 0 && (size_t)length < sizeof(command));

    if (strncmp(command, "SET ", 4) == 0)
    {
        const char* options = strchr(command + 4, ' ');
        assert(options && strcmp(options, " 1 EX 60 NX") == 0);
        size_t key_len = (size_t)(options - (command + 4));
        assert(key_len < sizeof(stored_key));
        memcpy(stored_key, command + 4, key_len);
        stored_key[key_len] = '\0';
        return &ok;
    }

    assert(strncmp(command, "DEL ", 4) == 0);
    deleted.integer = strcmp(stored_key, command + 4) == 0;
    if (deleted.integer)
        stored_key[0] = '\0';

    return &deleted;
}

void freeReplyObject(void* reply)
{
    assert(reply);
}

static int request(chttpx_request_t* req)
{
    chttpx_response_t response = 0;
    chttpx_middleware_result_t result = pow_ddos_middleware(req, &response);
    return result == next ? 0 : response;
}

static void configure(const char* value, const char* type, const char* service)
{
    setenv("POW_DDOS_DIFFICULTY", value, 1);
    setenv("TYPE", type, 1);
    warnings = 0;
    pow_ddos_init(service);
}

int main(void)
{
    chttpx_request_t req = {.debug = "1"};
    const char* invalid[] = {"", "-1", "0", "33", "100000", "2x", " 3", "999999999999999999999999"};

    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++)
    {
        configure(invalid[i], "PROD", "auth");
        assert(request(&req) == 202 && req.message.difficulty == 1);
        assert(warnings == 1);
    }

    configure("3", "DEV", "auth");
    assert(request(&req) == 0);

    configure("3", "PROD", "auth");
    assert(request(&req) == 202 && req.message.difficulty == 3 && !warnings);

    char challenge[64];
    memcpy(challenge, req.message.challenge, sizeof(challenge));
    req.challenge = challenge;
    req.nonce = "123";

    digest[1] = 0x0F;
    assert(request(&req) == 0);
    assert(request(&req) == 202);
    assert(strcmp(challenge, req.message.challenge) != 0);

    memcpy(challenge, req.message.challenge, sizeof(challenge));
    digest[1] = 0x10;
    assert(request(&req) == 202);

    configure("32", "PROD", "http");
    assert(request(&req) == 202 && req.message.difficulty == 32 && !warnings);
    memset(digest, 0, sizeof(digest));
    digest[15] = 0x01;
    memcpy(challenge, req.message.challenge, sizeof(challenge));
    assert(request(&req) == 202);

    digest[15] = 0;
    memcpy(challenge, req.message.challenge, sizeof(challenge));
    char nonce[225];
    memset(nonce, '1', sizeof(nonce) - 1);
    nonce[sizeof(nonce) - 1] = '\0';
    req.nonce = nonce;
    hash_input_len = 0;
    assert(request(&req) == 202 && hash_input_len == 0);

    nonce[223] = '\0';
    memcpy(challenge, req.message.challenge, sizeof(challenge));
    assert(request(&req) == 0 && hash_input_len == 255);

    req.challenge = NULL;
    assert(request(&req) == 202);
    memcpy(challenge, req.message.challenge, sizeof(challenge));
    req.challenge = challenge;
    configure("32", "PROD", "auth");
    assert(request(&req) == 202);

    memcpy(challenge, req.message.challenge, sizeof(challenge));
    hash_error = 1;
    assert(request(&req) == 500);
    hash_error = 0;
    redis_error = 1;
    assert(request(&req) == 500);
    req.challenge = NULL;
    assert(request(&req) == 500);
    redis_error = 0;
    random_error = 1;
    assert(request(&req) == 500);

    return 0;
}
