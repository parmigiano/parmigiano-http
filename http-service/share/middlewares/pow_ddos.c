#include "middlewarex.h"

#include "logger.h"
#include "redis/redis.h"

#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <openssl/rand.h>
#include <openssl/sha.h>

#define POW_DEFAULT_DIFFICULTY 1
#define POW_MAX_DIFFICULTY 32
#define POW_CHALLENGE_BYTES 16
#define POW_CHALLENGE_LEN (2 * POW_CHALLENGE_BYTES)
#define POW_CHALLENGE_TTL 60

static const char* pow_service;
static int pow_difficulty = POW_DEFAULT_DIFFICULTY;
static bool pow_debug_enabled;

static int parse_difficulty(const char* value)
{
    if (!value)
        return POW_DEFAULT_DIFFICULTY;

    char* end = NULL;
    errno = 0;
    long parsed = strtol(value, &end, 10);

    if (errno == 0 && value[0] >= '0' && value[0] <= '9' && *end == '\0' && parsed >= 1 && parsed <= POW_MAX_DIFFICULTY)
        return (int)parsed;

    logger_warn("Invalid POW_DDOS_DIFFICULTY, expected 1..%d, using %d", POW_MAX_DIFFICULTY, POW_DEFAULT_DIFFICULTY);
    return POW_DEFAULT_DIFFICULTY;
}

/* Called during route registration, before the server starts accepting requests. */
void pow_ddos_init(const char* service)
{
    const char* type = getenv("TYPE");
    pow_debug_enabled = type && strcmp(type, "DEV") == 0;
    pow_difficulty = parse_difficulty(getenv("POW_DDOS_DIFFICULTY"));
    pow_service = service;
}

static int generate_challenge(char challenge[POW_CHALLENGE_LEN + 1])
{
    static const char hex[] = "0123456789abcdef";
    unsigned char bytes[POW_CHALLENGE_BYTES];

    if (RAND_bytes(bytes, sizeof(bytes)) != 1)
        return 0;

    for (size_t i = 0; i < sizeof(bytes); i++)
    {
        challenge[2 * i] = hex[bytes[i] >> 4];
        challenge[2 * i + 1] = hex[bytes[i] & 0x0F];
    }
    challenge[POW_CHALLENGE_LEN] = '\0';

    redisReply* reply = redis_command("SET pow:%s:%d:%s 1 EX %d NX", pow_service, pow_difficulty, challenge, POW_CHALLENGE_TTL);
    int saved = redis_reply_is_ok(reply);
    if (reply)
        freeReplyObject(reply);

    return saved;
}

static int hash_matches_difficulty(const unsigned char hash[SHA256_DIGEST_LENGTH], int difficulty)
{
    /* Difficulty counts leading hexadecimal zeroes, two per digest byte. */
    if (difficulty < 1 || difficulty > POW_MAX_DIFFICULTY || difficulty > SHA256_DIGEST_LENGTH * 2)
        return 0;

    int full_bytes = difficulty / 2;
    for (int i = 0; i < full_bytes; i++)
    {
        if (hash[i] != 0)
            return 0;
    }

    return difficulty % 2 == 0 || (hash[full_bytes] & 0xF0) == 0;
}

/* 1 accepted, 0 issue a new challenge, -1 internal error. */
static int pow_ddos_verify(chttpx_request_t* req)
{
    const char* challenge = cHTTPX_HeaderGet(req, "Pow-Challenge");
    const char* nonce = cHTTPX_HeaderGet(req, "Pow-Nonce");

    if (!challenge || !nonce || !nonce[0])
        return 0;

    if (strnlen(challenge, POW_CHALLENGE_LEN + 1) != POW_CHALLENGE_LEN || strspn(challenge, "0123456789abcdef") != POW_CHALLENGE_LEN)
        return 0;

    char input[256];
    size_t nonce_space = sizeof(input) - POW_CHALLENGE_LEN;
    if (strnlen(nonce, nonce_space) == nonce_space)
        return 0;

    int length = snprintf(input, sizeof(input), "%s%s", challenge, nonce);
    if (length < 0 || (size_t)length >= sizeof(input))
        return 0;

    unsigned char hash[SHA256_DIGEST_LENGTH];
    if (!SHA256((const unsigned char*)input, (size_t)length, hash))
        return -1;

    if (!hash_matches_difficulty(hash, pow_difficulty))
        return 0;

    /* Only one request can consume a live challenge issued by this service. */
    redisReply* reply = redis_command("DEL pow:%s:%d:%s", pow_service, pow_difficulty, challenge);
    if (!reply)
        return -1;

    int consumed = -1;
    if (reply->type == REDIS_REPLY_INTEGER && (reply->integer == 0 || reply->integer == 1))
        consumed = (int)reply->integer;

    freeReplyObject(reply);
    return consumed;
}

chttpx_middleware_result_t pow_ddos_middleware(chttpx_request_t* req, chttpx_response_t* res)
{
    if (pow_debug_enabled)
    {
        const char* debug = cHTTPX_HeaderGet(req, "X-Debug");
        if (debug && strcmp(debug, "1") == 0)
            return next;
    }

    if (!pow_service)
        goto error;

    int verified = pow_ddos_verify(req);
    if (verified < 0)
        goto error;

    if (verified == 1)
        return next;

    char challenge[POW_CHALLENGE_LEN + 1];
    if (!generate_challenge(challenge))
        goto error;

    chttpx_json_t* root = cHTTPX_JsonObject(req);
    chttpx_json_t* message = cHTTPX_JsonObject(req);

    if (!root || !message || cHTTPX_JsonString(message, "challenge", challenge) != 0 ||
        cHTTPX_JsonNumber(message, "difficulty", pow_difficulty) != 0 || cHTTPX_JsonChild(root, "message", message) != 0)
        goto error;

    *res = cHTTPX_ResJsonObject(cHTTPX_StatusAccepted, root);
    return out;

error:
    *res = cHTTPX_ResError(cHTTPX_StatusInternalServerError, cHTTPX_i18n_t("error.something-went-wrong", req->language));
    return out;
}
