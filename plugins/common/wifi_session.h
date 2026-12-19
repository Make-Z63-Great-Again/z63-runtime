#ifndef Z63_WIFI_SESSION_H
#define Z63_WIFI_SESSION_H
#include "zmod_abi.h"

/* Optional protocol shared only by the producer and consumers. No callbacks
 * or pointers cross modules. A CAS submits a request or acknowledges it. */
#define WIFI_SESSION_ID 24u
#define WIFI_SESSION_VERSION 1u
typedef struct {
    uint8_t auth, hidden;
    char ssid[Z63_WIFI_SSID_MAX + 1];
    char pass[Z63_WIFI_PASS_MAX + 1];
} wifi_profile_t;

typedef struct {
    uint32_t version, pending;
    z63_wifi_status_t status;
    wifi_profile_t active;
    wifi_profile_t request;
} wifi_session_t;

static inline int wifi_profile_valid(const wifi_profile_t *profile)
{
    return profile->ssid[0] && !profile->ssid[Z63_WIFI_SSID_MAX] &&
           !profile->pass[Z63_WIFI_PASS_MAX] && profile->auth <= Z63_WIFI_WEP &&
           profile->hidden <= 1 &&
           ((profile->auth == Z63_WIFI_OPEN) == !profile->pass[0]);
}

/* Render the actual SSID bytes unambiguously, including non-UTF-8 SSIDs.
 * Percent escapes keep arbitrary SSID bytes within the stock menu font. */
static inline void wifi_ssid_label(char *out, const char *prefix, const char *ssid)
{
    static const char hex[] = "0123456789ABCDEF";
    while (*prefix) *out++ = *prefix++;
    for (unsigned i = 0; ssid[i]; i++) {
        unsigned c = (uint8_t)ssid[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z' && c != 'j' && c != 'q') ||
            (c >= '0' && c <= '9') || c == ' ' || c == '.' || c == '-') {
            *out++ = (char)c;
        } else {
            *out++ = '%';
            *out++ = hex[c >> 4];
            *out++ = hex[c & 15];
        }
    }
    *out = 0;
}
#endif
