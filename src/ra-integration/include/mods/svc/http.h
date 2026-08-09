#pragma once

#if defined(__has_include_next) && __has_include_next(<mods/svc/http.h>)
#include_next <mods/svc/http.h>
#else

#include "mods/api.h"

#define HTTP_SERVICE_ID "dev.twilitrealm.dusklight.http"
#define HTTP_SERVICE_MAJOR 1u
#define HTTP_SERVICE_MINOR 1u
#define HTTP_URL_MAX_SIZE 4096u
#define HTTP_HEADER_MAX_COUNT 32u
#define HTTP_HEADER_NAME_MAX_SIZE 128u
#define HTTP_HEADER_VALUE_MAX_SIZE 4096u
#define HTTP_HEADER_AGGREGATE_MAX_SIZE (16u * 1024u)
#define HTTP_REQUEST_BODY_MAX_SIZE (64u * 1024u)
#define HTTP_RESPONSE_MAX_SIZE (2u * 1024u * 1024u)

typedef enum HttpMethod { HTTP_METHOD_GET = 1, HTTP_METHOD_POST = 2 } HttpMethod;
typedef enum HttpResult {
    HTTP_RESULT_OK = 0,
    HTTP_RESULT_UNAVAILABLE = 1,
    HTTP_RESULT_CANCELED = 2,
    HTTP_RESULT_RESPONSE_TOO_LARGE = 3,
    HTTP_RESULT_FAILED = 4,
    HTTP_RESULT_TIMEOUT = 5,
} HttpResult;

typedef struct HttpHeader {
    uint32_t struct_size;
    const char* name;
    size_t name_size;
    const char* value;
    size_t value_size;
} HttpHeader;

typedef struct HttpRequestDesc {
    uint32_t struct_size;
    HttpMethod method;
    const char* url;
    size_t url_size;
    const HttpHeader* headers;
    size_t header_count;
    const uint8_t* body;
    size_t body_size;
    uint32_t timeout_ms;
    uint32_t max_response_size;
} HttpRequestDesc;

typedef struct HttpRequestHandle { uint64_t value; } HttpRequestHandle;
typedef struct HttpResponseView {
    uint32_t struct_size;
    HttpResult result;
    uint32_t status_code;
    const HttpHeader* headers;
    size_t header_count;
    const uint8_t* body;
    size_t body_size;
} HttpResponseView;
typedef void (*HttpCompletionFn)(ModContext*, HttpRequestHandle,
    const HttpResponseView*, void*);

typedef struct HttpService {
    ServiceHeader header;
    ModResult (*begin)(ModContext*, const HttpRequestDesc*, HttpCompletionFn,
        void*, HttpRequestHandle*);
    ModResult (*cancel)(ModContext*, HttpRequestHandle);
} HttpService;

#ifdef __cplusplus
#include "mods/service.hpp"

#if defined(__has_include) && __has_include(<mods/meta.hpp>)
template <>
struct mods::ServiceTraits<HttpService> {
    static constexpr const char* id = HTTP_SERVICE_ID;
    static constexpr uint16_t major_version = HTTP_SERVICE_MAJOR;
};
#else
template <>
struct dusk::mods::ServiceTraits<HttpService> {
    static constexpr const char* id = HTTP_SERVICE_ID;
    static constexpr uint16_t major_version = HTTP_SERVICE_MAJOR;
};
#endif
#endif

#endif
