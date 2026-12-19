/* Included by qr_scan. Only the scanner interprets QR syntax and owns the
 * per-boot history. The STA provider sees a request only after confirmation. */
#define QR_WIFI_LIST 2u
#define QR_WIFI_DECLINES 16u
typedef struct {
    wifi_profile_t pending;
    wifi_profile_t declined[QR_WIFI_DECLINES];
    unsigned count, next, waiting;
    uint32_t seen;
} qr_wifi_t;

static int wifi_escape(char c)
{
    return c == ';' || c == '\\' || c == ',' || c == ':';
}

int qr_wifi_parse(const char *text, wifi_profile_t *profile)
{
    if (!text || !profile) return 0;
    const char *prefix = "WIFI:";
    while (*prefix) if (*text++ != *prefix++) return 0;
    zmod_memzero(profile, sizeof(*profile));
    unsigned fields = 0;
    while (*text && *text != ';') {
        unsigned field;
        char value[Z63_WIFI_PASS_MAX + 1];
        char *out = value;
        unsigned capacity = sizeof(value);
        switch (*text++) {
        case 'T': field = 1; break;
        case 'S': field = 2; out = profile->ssid; capacity = sizeof(profile->ssid); break;
        case 'P': field = 4; out = profile->pass; capacity = sizeof(profile->pass); break;
        case 'H': field = 8; break;
        default: return 0;
        }
        if (*text++ != ':' || (fields & field)) return 0;
        fields |= field;
        unsigned size = 0;
        while (*text && *text != ';') {
            char c = *text++;
            if (c == '\\') {
                c = *text++;
                if (!wifi_escape(c)) return 0;
            }
            if (size + 1 >= capacity) return 0;
            out[size++] = c;
        }
        if (*text++ != ';') return 0;
        out[size] = 0;
        if (field == 1) {
            if (!zmod_strcmp(value, "WPA")) profile->auth = Z63_WIFI_WPA;
            else if (!zmod_strcmp(value, "WPA2")) profile->auth = Z63_WIFI_WPA2;
            else if (!zmod_strcmp(value, "WEP")) profile->auth = Z63_WIFI_WEP;
            else if (zmod_strcmp(value, "nopass")) return 0;
        }
        if (field == 8) {
            if (!zmod_strcmp(value, "true")) profile->hidden = 1;
            else if (zmod_strcmp(value, "false")) return 0;
        }
    }
    return *text == ';' && !text[1] && (fields & 3) == 3 && wifi_profile_valid(profile);
}

#if Z63_QR_WIFI_PROMPT
static int same_network(const wifi_profile_t *a, const wifi_profile_t *b)
{
    return a->auth == b->auth && !zmod_strcmp(a->ssid, b->ssid) && !zmod_strcmp(a->pass, b->pass);
}
#endif
