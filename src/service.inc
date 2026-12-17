static const char mainFile[] = GAUGE_DATA_DIR "/service.v1", backup[] = GAUGE_DATA_DIR "/service.bak",
                  seed[] = GAUGE_DATA_DIR "/service.seed";
static void encode(Base b, char *out) {
    int n = snprintf(out, 96, "V1 %u %u %u %u %u ", b.gen, b.date, b.km, b.ticks, b.source);
    unsigned h = 2166136261u;
    for (int i = 0; i < n; i++)
        h = (h ^ (unsigned char)out[i]) * 16777619u;
    snprintf(out + n, 16, "%08x\n", h);
}
static int fetch(const char *path, Base &b) {
    char raw[128], s[128];
    FILE *f = fopen(path, "rb");
    if (!f)
        return errno == ENOENT ? 0 : -1;
    size_t n = fread(raw, 1, sizeof raw, f);
    bool ok = feof(f) && !ferror(f);
    fclose(f);
    if (!ok || n >= sizeof raw)
        return -1;
    raw[n] = 0;
    if (sscanf(raw, "V1 %u %u %u %u %u", &b.gen, &b.date, &b.km, &b.ticks, &b.source) != 5 || !b.gen ||
        b.date < 20260101 || b.date > 20991231 || b.km > 999999 || !b.ticks ||
        (b.source != 0x583d && b.source != 0x48c8))
        return -1;
    encode(b, s);
    return n == strlen(s) && !memcmp(raw, s, n) ? 1 : -1;
}
static bool persist(const char *path, Base b) {
    char s[128];
    encode(b, s);
    Base v;
    if (!writeFileAtomically(path, s, true))
        return false;
    int fd = open(kDataDir, O_RDONLY);
    if (fd < 0)
        return false;
    bool ok = !fsync(fd);
    close(fd);
    return ok && fetch(path, v) == 1 && v.gen == b.gen && v.km == b.km && v.date == b.date &&
           v.ticks == b.ticks;
}
Base loadBase() {
    Base a, b;
    int i = fetch(mainFile, a), j = fetch(backup, b);
    if (i == 1) {
        if (j == 1 && b.gen > a.gen) {
            persist(mainFile, b);
            return b;
        }
        return a;
    }
    if (j == 1) {
        persist(mainFile, b);
        return b;
    }
    if (!i && !j && fetch(seed, a) == 1 && a.gen == 1 && a.source == 0x583d && persist(backup, a) &&
        persist(mainFile, a))
        return a;
    return Base();
}
bool commitBase(Base prev, Base next) {
    Base a;
    return prev.gen && next.gen && next.gen == prev.gen + 1 && fetch(mainFile, a) == 1 &&
           a.gen == prev.gen && a.date == prev.date && a.km == prev.km && a.ticks == prev.ticks &&
           persist(backup, a) && persist(mainFile, next);
}
