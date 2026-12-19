static int card_alias_read(char *out,size_t cap,size_t *size){
 int32_t fd=OPEN("A:\\NIKONR~1\\PATHS.IDX",0,0);if(fd<0)return 0;
 uint32_t got=0;int32_t rc=READ(fd,out,cap,&got);int32_t closed=CLOSE(fd);
 if(rc||closed||got>=cap)return -1;*size=got;return 1;
}
static int card_indexed_alias(const char *relative, char *out, size_t capacity)
{
    char index[4096];
    size_t size = 0;
    int loaded = card_alias_read(index, sizeof(index), &size);
    if (loaded <= 0) return loaded;
    size_t wanted = 0;
    while (relative[wanted]) ++wanted;
    for (size_t first = 0; first < size;) {
        size_t end = first;
        while (end < size && index[end] != '\n') ++end;
        size_t tab = first;
        while (tab < end && index[tab] != '\t') ++tab;
        if (tab - first == wanted && !memcmp(index + first, relative, wanted)) {
            static const char prefix[] = "A:\\NIKONR~1\\";
            if (tab == end || end - tab - 1 + sizeof(prefix) > capacity)
                return -1;
            size_t used = sizeof(prefix) - 1, base = 0, ext = 0;
            int dotted = 0;
            memcpy(out, prefix, used);
            for (size_t i = tab + 1; i < end; ++i) {
                char c = index[i];
                if (c == '/') {
                    if (!base || (dotted && !ext)) return -1;
                    base = ext = 0; dotted = 0; out[used++] = '\\';
                } else if (c == '.') {
                    if (!base || dotted) return -1;
                    dotted = 1; out[used++] = c;
                } else {
                    if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                          c == '_' || c == '-' || c == '~')) return -1;
                    if (dotted ? ++ext > 3 : ++base > 8) return -1;
                    out[used++] = c;
                }
            }
            if (!base || (dotted && !ext)) return -1;
            out[used] = 0;
            return 1;
        }
        first = end + 1;
    }
    return 0;
}

