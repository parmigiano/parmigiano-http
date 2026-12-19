#ifndef TEST_LIBCHTTPX_H
#define TEST_LIBCHTTPX_H

typedef enum { next, out } chttpx_middleware_result_t;
typedef int chttpx_response_t;

typedef struct
{
    char challenge[64];
    int difficulty;
} chttpx_json_t;

typedef struct
{
    const char* debug;
    const char* challenge;
    const char* nonce;
    chttpx_json_t message;
} chttpx_request_t;

#define cHTTPX_StatusAccepted 202
#define cHTTPX_StatusInternalServerError 500
#define cHTTPX_JsonObject(req) (&(req)->message)
#define cHTTPX_JsonChild(root, name, child) 0
#define cHTTPX_ResJsonObject(status, root) (status)
#define cHTTPX_ResError(status, message) (status)

const char* cHTTPX_HeaderGet(chttpx_request_t* req, const char* name);
int cHTTPX_JsonString(chttpx_json_t* obj, const char* name, const char* value);
int cHTTPX_JsonNumber(chttpx_json_t* obj, const char* name, int value);

#endif
