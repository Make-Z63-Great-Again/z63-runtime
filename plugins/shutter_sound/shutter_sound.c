#include "shutter_sound.h"
#include "../common/zmod_draw.h"

#define CONFIG_PATH "NikonRuntime/data/shutter_sound/config.ini"
#define WAV_DIR "NikonRuntime/data/shutter_sound/"
/* 5 stock native rows + Silent + up to 13 WAVs must fit 16 menu options. */
#define MAX_FILES 13u
static char filenames[MAX_FILES][64];
static uint32_t file_count, selected_file;
#define TAG "shutter_sound"
#define FADE_SAMPLES 32u

typedef const uint8_t *(*read_at_fn)(void *, size_t, size_t);

static struct {
    int32_t (*open)(const char *, uint32_t);
    int32_t (*read)(int32_t, void *, size_t);
    int32_t (*write)(int32_t, const void *, size_t);
    z63_status_t (*close)(int32_t);
    int64_t (*seek)(int32_t, int64_t, uint32_t);
    z63_status_t (*log)(uint32_t, const char *, const char *);
    z63_status_t (*menu)(const z63_menu_item_t *);
    z63_status_t (*cas)(uint32_t, uint32_t, const void *, const void *, size_t);
} services;

static z63_shutter_mode_t selected;
static int bound;
static z63_shutter_audio_table_t stock, current, replacement;

static uint32_t le16(const uint8_t *p)
{
    return p[0] | ((uint32_t)p[1] << 8);
}

static uint32_t le32(const uint8_t *p)
{
    return le16(p) | (le16(p + 2) << 16);
}

static int fourcc(const uint8_t *p, const char *id)
{
    return p[0] == id[0] && p[1] == id[1] && p[2] == id[2] && p[3] == id[3];
}

static int32_t pcm(const uint8_t *p, unsigned width)
{
    if (width == 1) {
        return ((int32_t)p[0] - 128) * 256;
    }
    int32_t value = (int32_t)le16(p);
    return value >= 32768 ? value - 65536 : value;
}

static int32_t mono(const uint8_t *p, unsigned width, unsigned channels)
{
    int32_t left = pcm(p, width);
    return channels == 2 ? (left + pcm(p + width, width)) / 2 : left;
}

static void finalize(z63_shutter_audio_table_t *out, uint32_t count, uint32_t gain)
{
    uint32_t crc = UINT32_MAX;
    for (size_t i = 0; i < Z63_SHUTTER_MAX_SAMPLES; ++i) {
        if (i >= count || gain == 0) {
            out->samples[i] = 0;
        }
        uint32_t sample = (uint16_t)out->samples[i];
        for (unsigned byte = 0; byte < 2; ++byte) {
            crc ^= sample & 0xffu;
            sample >>= 8;
            for (unsigned bit = 0; bit < 8; ++bit) {
                crc = (crc >> 1) ^ ((crc & 1u) ? 0xedb88320u : 0u);
            }
        }
    }
    out->magic = Z63_SHUTTER_AUDIO_MAGIC;
    out->sample_rate = Z63_SHUTTER_RATE;
    out->sample_count = count;
    out->gain_pct = gain;
    out->crc32 = ~crc;
}

static z63_status_t parse(read_at_fn read_at, void *source, size_t len, z63_shutter_mode_t mode,
                           z63_shutter_audio_table_t *out)
{
    if (out == NULL) {
        return Z63_ERR_INVALID;
    }
    if (mode == Z63_SHUTTER_SILENT) {
        finalize(out, Z63_SHUTTER_MAX_SAMPLES, 0);
        return Z63_OK;
    }
    if ((mode != Z63_SHUTTER_NORMAL && mode != Z63_SHUTTER_QUIET) ||
        source == NULL || len < 12 || len > Z63_SHUTTER_MAX_WAV) {
        return Z63_ERR_INVALID;
    }
    const uint8_t *p = read_at(source, 0, 12);
    if (p == NULL) {
        return Z63_ERR_IO;
    }
    if (!fourcc(p, "RIFF") || !fourcc(p + 8, "WAVE") || le32(p + 4) != len - 8) {
        return Z63_ERR_INVALID;
    }

    size_t data_offset = 0, data_size = 0;
    unsigned channels = 0, width = 0;
    uint32_t rate = 0;
    for (size_t offset = 12; offset < len;) {
        if (len - offset < 8) {
            return Z63_ERR_INVALID;
        }
        p = read_at(source, offset, 8);
        if (p == NULL) {
            return Z63_ERR_IO;
        }
        uint32_t size = le32(p + 4);
        offset += 8;
        if (size > len - offset || (size & 1u) > len - offset - size) {
            return Z63_ERR_INVALID;
        }
        if (fourcc(p, "fmt ")) {
            if (rate != 0 || size < 16) {
                return Z63_ERR_INVALID;
            }
            p = read_at(source, offset, 16);
            if (p == NULL) {
                return Z63_ERR_IO;
            }
            channels = le16(p + 2);
            rate = le32(p + 4);
            unsigned bits = le16(p + 14);
            width = bits / 8;
            if (le16(p) != 1 || (channels != 1 && channels != 2) ||
                (bits != 8 && bits != 16) || rate < 8000 || rate > 48000 ||
                le16(p + 12) != channels * width || le32(p + 8) != rate * channels * width) {
                return Z63_ERR_INVALID;
            }
        } else if (fourcc(p, "data")) {
            if (data_offset != 0) {
                return Z63_ERR_INVALID;
            }
            data_offset = offset;
            data_size = size;
        }
        offset += size + (size & 1u);
    }
    unsigned stride = channels * width;
    if (stride == 0 || data_size == 0 || data_size % stride != 0) {
        return Z63_ERR_INVALID;
    }

    uint32_t frames = (uint32_t)(data_size / stride);
    uint32_t count = (uint32_t)(((uint64_t)frames * Z63_SHUTTER_RATE + rate - 1) / rate);
    if (count > Z63_SHUTTER_MAX_SAMPLES) {
        count = Z63_SHUTTER_MAX_SAMPLES;
    }
    uint32_t fade = count < FADE_SAMPLES ? count : FADE_SAMPLES;
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t phase = i * rate;
        uint32_t index = phase / Z63_SHUTTER_RATE;
        int32_t fraction = (int32_t)(phase % Z63_SHUTTER_RATE);
        unsigned pair = index + 1 < frames ? 2u : 1u;
        p = read_at(source, data_offset + index * stride, pair * stride);
        if (p == NULL) {
            return Z63_ERR_IO;
        }
        int32_t a = mono(p, width, channels);
        int32_t b = pair == 2 ? mono(p + stride, width, channels) : a;
        int32_t sample = (a * ((int32_t)Z63_SHUTTER_RATE - fraction) + b * fraction) /
                         (int32_t)Z63_SHUTTER_RATE;
        uint32_t remaining = count - 1 - i;
        if (remaining < fade) {
            sample = fade == 1 ? 0 : sample * (int32_t)remaining / (int32_t)(fade - 1);
        }
        out->samples[i] = (int16_t)(mode == Z63_SHUTTER_QUIET ? sample / 2 : sample);
    }
    finalize(out, count, mode == Z63_SHUTTER_QUIET ? 50 : 100);
    return Z63_OK;
}

static const uint8_t *memory_read(void *source, size_t offset, size_t len)
{
    (void)len;
    return (const uint8_t *)source + offset;
}

z63_status_t z63_shutter_parse_wav(const uint8_t *wav, size_t len, z63_shutter_mode_t mode,
                                  z63_shutter_audio_table_t *out)
{
    return parse(memory_read, (void *)wav, len, mode, out);
}

typedef struct {
    int32_t fd;
    size_t size, start, used;
    uint8_t buffer[1024];
} card_source_t;

static const uint8_t *card_read(void *source, size_t offset, size_t len)
{
    card_source_t *card = source;
    if (offset >= card->start && offset - card->start <= card->used &&
        len <= card->used - (offset - card->start)) {
        return card->buffer + (offset - card->start);
    }
    if (services.seek(card->fd, (int64_t)offset, Z63_SEEK_SET) != (int64_t)offset) {
        return NULL;
    }
    size_t length = card->size - offset;
    if (length > sizeof(card->buffer)) {
        length = sizeof(card->buffer);
    }
    card->start = offset;
    card->used = 0;
    while (card->used < length) {
        int32_t n = services.read(card->fd, card->buffer + card->used, length - card->used);
        if (n <= 0 || (size_t)n > length - card->used) {
            return NULL;
        }
        card->used += (size_t)n;
    }
    return card->buffer;
}

static z63_status_t load_audio(z63_shutter_mode_t mode)
{
    if (mode == Z63_SHUTTER_SILENT) {
        return z63_shutter_parse_wav(NULL, 0, mode, &replacement);
    }
    char path[sizeof(WAV_DIR) + 64];
    size_t pos = zmod_append_str(path, sizeof(path), 0, WAV_DIR);
    (void)zmod_append_str(path, sizeof(path), pos, filenames[selected_file]);
    int32_t fd = services.open(path, Z63_O_RDONLY);
    if (fd < 0) {
        return Z63_ERR_IO;
    }
    int64_t size = services.seek(fd, 0, Z63_SEEK_END);
    z63_status_t status = Z63_ERR_INVALID;
    if (size < 0) {
        status = Z63_ERR_IO;
    } else if (size <= Z63_SHUTTER_MAX_WAV) {
        card_source_t card;
        card.fd = fd;
        card.size = (size_t)size;
        card.start = 0;
        card.used = 0;
        status = parse(card_read, &card, card.size, mode, &replacement);
    }
    z63_status_t close_status = services.close(fd);
    return status == Z63_OK ? close_status : status;
}

static void copy_table(z63_shutter_audio_table_t *dst, const z63_shutter_audio_table_t *src)
{
    uint8_t *out = (uint8_t *)dst;
    const uint8_t *in = (const uint8_t *)src;
    for (size_t i = 0; i < sizeof(*dst); ++i) {
        out[i] = in[i];
    }
}

static z63_status_t apply(z63_shutter_mode_t mode)
{
    const z63_shutter_audio_table_t *next = &stock;
    if (mode != Z63_SHUTTER_STOCK) {
        z63_status_t status = load_audio(mode);
        if (status != Z63_OK) {
            return status;
        }
        next = &replacement;
    }
    z63_status_t status = services.cas(Z63_TABLE_AUDIO_SHUTTER, 0, &current, next, sizeof(*next));
    if (status == Z63_OK) {
        copy_table(&current, next);
    }
    return status;
}

z63_status_t z63_shutter_bind(const z63_shutter_audio_table_t *expected_orig)
{
    if (services.cas == NULL) {
        return Z63_ERR_DENIED;
    }
    if (bound) {
        return Z63_ERR_BUSY;
    }
    if (expected_orig == NULL) {
        return Z63_ERR_INVALID;
    }
    copy_table(&stock, expected_orig);
    copy_table(&current, &stock);
    z63_status_t status = apply(selected);
    bound = status == Z63_OK;
    return status;
}

static void change_selection(uint32_t value, uint32_t file);

static uint32_t native_selected_row(void *ctx)
{
    (void)ctx;
    if (selected == Z63_SHUTTER_STOCK) return UINT32_MAX;
    if (selected == Z63_SHUTTER_SILENT) return UINT32_MAX;
    return 5u + selected_file;
}

static void change_mode(uint32_t value, void *ctx)
{
    (void)ctx;
    if (value == 0) change_selection(Z63_SHUTTER_STOCK, selected_file);
    else if (value == 1) change_selection(Z63_SHUTTER_SILENT, selected_file);
    else if (value < 2u + file_count) change_selection(Z63_SHUTTER_NORMAL, value - 2u);
}

static void native_select(uint32_t value, void *ctx)
{
    change_mode(value, ctx);
}

static void menu_anchor_change(uint32_t value, void *ctx)
{
    (void)value;
    (void)ctx;
}

static z63_status_t register_menu_anchor(void)
{
    static const char *const labels[] = {"Shutter Sound"};
    const z63_menu_item_t item = {
        "shutter.mode", "Shutter Sound", 1u, 0u, labels, menu_anchor_change, NULL
    };
    return services.menu(&item);
}

static z63_status_t register_native(const z63_api_t *api)
{
    if (api->struct_size < offsetof(z63_api_t, native_enum_register) +
        sizeof(api->native_enum_register) || !api->native_enum_register)
        return Z63_OK;
    static const char *const stock_labels[] = {"Type A", "Type B", "Type C", "Type D", "Type E"};
    static const char *rows[32];
    static int16_t sources[32];
    static uint32_t values[32];
    uint32_t count = 5u + file_count;
    for (uint32_t i = 0; i < count; ++i) {
        rows[i] = i < 5 ? stock_labels[i] : filenames[i - 5];
        sources[i] = i < 5 ? (int16_t)i : -1;
        values[i] = i < 5 ? 0 : i - 3;
    }
    const z63_native_enum_registration_t registration = {
        .struct_size = sizeof(registration), .target = Z63_NATIVE_ENUM_SHUTTER_TYPE,
        .count = count, .labels = rows, .summary_labels = rows, .source_rows = sources,
        .values = values, .get_selected = native_selected_row, .on_select = native_select,
        .title = "快门声音", .menu_id = "shutter.mode"
    };
    return api->native_enum_register(&registration);
}

static void save_config(void)
{
    char config[80] = "mode=0\n";
    config[5] = (char)('0' + selected);
    size_t length = 7;
    if (selected == Z63_SHUTTER_QUIET || selected == Z63_SHUTTER_NORMAL) {
        length = zmod_append_str(config, sizeof(config), length, "file=");
        length = zmod_append_str(config, sizeof(config), length, filenames[selected_file]);
        length = zmod_append_str(config, sizeof(config), length, "\n");
    }
    int32_t fd = services.open(CONFIG_PATH, Z63_O_WRONLY | Z63_O_CREAT | Z63_O_TRUNC);
    if (fd >= 0) {
        int32_t size = services.write(fd, config, length);
        z63_status_t status = services.close(fd);
        if (size == (int32_t)length && status == Z63_OK) {
            return;
        }
    }
    (void)services.log(3, TAG, "Could not save shutter sound mode");
}

static void change_selection(uint32_t value, uint32_t file)
{
    if (services.cas == NULL || value > Z63_SHUTTER_SILENT ||
        ((value == Z63_SHUTTER_QUIET || value == Z63_SHUTTER_NORMAL) && file >= file_count)) return;
    uint32_t previous = selected_file;
    selected_file = file;
    if (bound && apply((z63_shutter_mode_t)value) != Z63_OK) {
        selected_file = previous;
        (void)services.log(3, TAG, "Could not apply shutter sound mode");
    } else {
        selected = (z63_shutter_mode_t)value;
        save_config();
    }
}

static int wav_name(const char *name)
{
    size_t n = 0;
    while (n < 64 && name[n]) {
        unsigned char c = (unsigned char)name[n++];
        if (c < 32 || c == 127 || c == '/' || c == '\\' || c == ':' || c == '=') return 0;
    }
    return n > 4 && n < 64 && zmod_strcasecmp_ascii(name + n - 4, ".wav") == 0;
}

static void scan_files(const z63_api_t *api)
{
    file_count = 0;
    selected_file = 0;
    if (api->dir_open && api->dir_read && api->dir_close) {
        int32_t fd = api->dir_open(WAV_DIR);
        if (fd >= 0) {
            z63_dir_entry_t entry;
            while (api->dir_read(fd, &entry) == Z63_OK) {
                if (entry.type != Z63_DIR_ENTRY_FILE || !wav_name(entry.name)) continue;
                uint32_t pos = 0;
                while (pos < file_count && zmod_strcmp(filenames[pos], entry.name) < 0) ++pos;
                if (pos < file_count && zmod_strcmp(filenames[pos], entry.name) == 0) continue;
                if (pos >= MAX_FILES) continue;
                if (file_count < MAX_FILES) ++file_count;
                for (uint32_t j = file_count - 1; j > pos; --j)
                    zmod_strcpy_bounded(filenames[j], 64, filenames[j - 1]);
                zmod_strcpy_bounded(filenames[pos], 64, entry.name);
            }
            z63_status_t closed = api->dir_close(fd);
            /* The ABI uses a non-OK read for end of directory. */
            if (closed != Z63_OK) file_count = 0;
        }
    }
}

static void load_config(void)
{
    char config[81];
    size_t used = 0;
    int32_t fd = services.open(CONFIG_PATH, Z63_O_RDONLY);
    if (fd < 0) return;
    int32_t count = 0;
    while (used < sizeof(config) - 1 &&
           (count = services.read(fd, config + used, sizeof(config) - 1 - used)) > 0) {
        if ((size_t)count > sizeof(config) - 1 - used) break;
        used += (size_t)count;
    }
    z63_status_t closed = services.close(fd);
    if (count != 0 || closed != Z63_OK || used < 7) return;
    config[used] = 0;
    if (config[0] != 'm' || config[1] != 'o' || config[2] != 'd' || config[3] != 'e' ||
        config[4] != '=' || config[5] < '0' || config[5] > '3' || config[6] != '\n') return;
    int found_file = 0;
    if (used > 7) {
        if (used < 14 || config[7] != 'f' || config[8] != 'i' || config[9] != 'l' ||
            config[10] != 'e' || config[11] != '=' || config[used - 1] != '\n') return;
        config[used - 1] = 0;
        if (!wav_name(config + 12) || zmod_strlen(config + 12) != used - 13) return;
        uint32_t i;
        for (i = 0; i < file_count; ++i)
            if (zmod_strcmp(config + 12, filenames[i]) == 0) break;
        if (i < file_count) { selected_file = i; found_file = 1; }
    }
    z63_shutter_mode_t mode = (z63_shutter_mode_t)(config[5] - '0');
    if ((mode == Z63_SHUTTER_QUIET || mode == Z63_SHUTTER_NORMAL) && !found_file) return;
    if (mode == Z63_SHUTTER_QUIET) mode = Z63_SHUTTER_NORMAL;
    selected = mode;
}

int z63_shutter_sound_entry(const z63_api_t *api, const z63_mod_ctx_t *ctx)
{
    (void)ctx;
    services.cas = NULL;
    bound = 0;
    if (api == NULL || api->abi_version < ZMOD_ABI_VERSION_1 ||
        api->struct_size < offsetof(z63_api_t, menu_poll_event)) {
        return Z63_ERR_UNSUPPORTED;
    }
    if ((api->caps & Z63_SHUTTER_REQUIRED_CAPS) != Z63_SHUTTER_REQUIRED_CAPS ||
        api->file_open == NULL || api->file_read == NULL || api->file_write == NULL ||
        api->file_close == NULL || api->file_seek == NULL || api->log_write == NULL ||
        api->ram_table_write == NULL || api->menu_register_item == NULL) {
        return Z63_ERR_DENIED;
    }
    services.open = api->file_open;
    services.read = api->file_read;
    services.write = api->file_write;
    services.close = api->file_close;
    services.seek = api->file_seek;
    services.log = api->log_write;
    services.menu = api->menu_register_item;
    selected = Z63_SHUTTER_STOCK;
    scan_files(api);
    load_config();
    z63_status_t status = register_menu_anchor();
    services.cas = api->ram_table_write;
    if (status == Z63_OK && api->struct_size >= offsetof(z63_api_t, session_record_define) +
        sizeof(api->session_record_define) && api->session_record_define) {
        /* Module-owned synthetic session baseline used by the emulation
         * adapter. This is not a dump of Nikon's stock PCM or an encoder
         * binding. Keeping it here leaves an absent plugin with no record. */
        for (unsigned i = 0; i < Z63_SHUTTER_MAX_SAMPLES; ++i)
            stock.samples[i] = i < 608 ? 8000 :
                (i < 640 ? (int16_t)(8000u * (639u - i) / 31u) : 0);
        finalize(&stock, 640, 100);
        status = api->session_record_define(Z63_TABLE_AUDIO_SHUTTER, &stock, sizeof(stock));
        if (status == Z63_OK)
            status = z63_shutter_bind(&stock);
    }
    if (status == Z63_OK)
        status = register_native(api);
    return status;
}

#if defined(__APPLE__) && (defined(__GNUC__) || defined(__clang__))
__attribute__((weak))
#endif
int zmod_entry(const z63_api_t *api, const z63_mod_ctx_t *ctx)
{
    return z63_shutter_sound_entry(api, ctx);
}
