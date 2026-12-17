// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Adapted from cerary MINIStats plugin-app/src/mini_stats_app.cpp
inline size_t utf8ToUtf16(const char* src, unsigned short* dst, size_t cap) {
    if (!dst || cap == 0) return 0;
    size_t out = 0;
    if (!src) {
        dst[0] = 0;
        return 0;
    }
    const unsigned char* p = reinterpret_cast<const unsigned char*>(src);
    while (*p && out + 1 < cap) {
        unsigned cp = 0;
        if (*p < 0x80) {
            cp = *p++;
        } else if ((*p & 0xE0) == 0xC0 && p[1]) {
            cp = (static_cast<unsigned>(p[0] & 0x1F) << 6) |
                 static_cast<unsigned>(p[1] & 0x3F);
            p += 2;
        } else if ((*p & 0xF0) == 0xE0 && p[1] && p[2]) {
            cp = (static_cast<unsigned>(p[0] & 0x0F) << 12) |
                 (static_cast<unsigned>(p[1] & 0x3F) << 6) |
                 static_cast<unsigned>(p[2] & 0x3F);
            p += 3;
        } else if ((*p & 0xF8) == 0xF0 && p[1] && p[2] && p[3]) {
            cp = '?';
            p += 4;
        } else {
            cp = '?';
            p += 1;
        }
        dst[out++] = static_cast<unsigned short>(cp <= 0xFFFF ? cp : '?');
    }
    dst[out] = 0;
    return out;
}

void sinkSetData(void* ctx, unsigned modelId, const char* text) {
    unsigned short u16[160];
    utf8ToUtf16(text ? text : "", u16, sizeof(u16) / sizeof(u16[0]));
    bmw::BasicString<unsigned short> ws(u16);
    static_cast<bmw::PluginApp*>(ctx)->updateModel(modelId, ws);
}

