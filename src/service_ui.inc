Base base, proposal;
Millis due[4], parkAt, kmAt, hoursAt, pairAt, expires;
unsigned motion;
unsigned odometer, km, hours;
int stage, jumpTo;
bool writing, failedSave;
void serviceLinkLost() {
    pairAt = parkAt = 0;
    stage = jumpTo = 0;
}
void cancelService() {
    serviceLinkLost();
    hoursAt = kmAt = 0;
}
char previous[6][40];
int dayNumber(unsigned date) {
    int y = date / 10000, m = date / 100 % 100, d = date % 100;
    if (m < 3) {
        m += 12;
        --y;
    }
    return 365 * y + y / 4 + (153 * (m - 3) + 2) / 5 + d;
}
unsigned today() {
    time_t t = time(NULL);
    struct tm v;
    if (!localtime_r(&t, &v) || v.tm_year < 126 || v.tm_year > 199)
        return 0;
    return (1900 + v.tm_year) * 10000 + (v.tm_mon + 1) * 100 + v.tm_mday;
}
bool fresh(Millis now, Millis t, Millis max) {
    return t > 0 && now >= t && double(now) - t <= max;
}
bool parked(Millis now) {
    const eng::Metrics &m = g_state.metrics;
    return motion == g_state.motion && (!m.hasGear || m.gear == 3 || !fresh(now, m.gearAtMs, 3000)) &&
           state.enabled && fresh(now, parkAt, 2500) && m.hasSpeed && m.speed == 0 &&
           fresh(now, m.speedAtMs, 5000);
}
bool plausible(unsigned k, unsigned h) {
    if (!base.gen || k < base.km || h < base.ticks)
        return false;
    double d = (h - base.ticks) / 36000.;
    unsigned date = today();
    return (d == 0 ? k == base.km : (k - base.km) <= 1 + d * 300) && date >= base.date &&
           d <= (dayNumber(date) - dayNumber(base.date) + 1) * 24 + .1;
}
void serviceReply(int op, const Byte *p, Millis now) {
    int n = p[0];
    p += 4;
    static unsigned failures[3];
    int slot = op == 13 ? 0 : op == 16 ? 2 : 1;
    bool ok = op == 13 ? g_state.history.parse(p, n, sent) : n != 0;
    if (!ok) {
        if (failures[slot] < 3)
            ++failures[slot];
        due[slot] = now + (5000LL << failures[slot]);
    } else if (op != 14)
        failures[slot] = 0;
    if (op == 13) {
        rec().event(2, now, "H %u %d", token, ok);
        return;
    }
    if (op == 14) {
        pairAt = 0;
        if (n == 11 && get32(p + 3) == get32(p + 7) && get32(p + 3) <= 1000254) {
            odometer = get32(p + 3);
            pairAt = sent;
        } else if (n)
            kmAt = 0;
    }
    if (op == 15) {
        if (n == 4 && fresh(now, pairAt, 3500) && p[3] != 255 && odometer >= p[3] &&
            odometer - p[3] <= 999999) {
            km = odometer - p[3];
            kmAt = pairAt;
        } else if (n)
            kmAt = 0;
        pairAt = 0;
    }
    if (op == 16 && n == 7) {
        hours = get32(p + 3);
        hoursAt = hours && hours < 0xfffffffdU ? sent : 0;
    }
}
int serviceOp(int page, Millis now) {
    if (page == 3) {
        if (now < due[0])
            return -1;
        due[0] = now + 15000;
        return 13;
    }
    if (page == 7) {
        if (pairAt)
            return 15;
        if (now >= due[1]) {
            due[1] = now + 30000;
            return 14;
        }
        if (now >= due[2]) {
            due[2] = now + 10000;
            return 16;
        }
    }
    if (stage && now >= due[3]) {
        due[3] = now + 1000;
        return 12;
    }
    return -1;
}
void refreshService(bmw::PluginApp *app) {
    char rows[6][40] = {{0}};
    int page, event = 0;
    Base next = {}, old = {};
    bool save = false;
    {
        MutexLock lock(g_dataMutex);
        page = g_state.visible;
        if (page != 7 && page != 8)
            return;
        Millis now = monoMs();
        if (stage && (motion != g_state.motion || now > expires || !state.enabled ||
                      (g_state.metrics.hasSpeed && g_state.metrics.speed > 0)))
            stage = 0;
        if (page == 7 && stage == 1 && parked(now) && fresh(now, kmAt, 5000) && fresh(now, hoursAt, 5000) &&
            plausible(km, hours) && today() >= base.date) {
            proposal.gen = base.gen + 1;
            proposal.date = today();
            proposal.km = km;
            proposal.ticks = hours;
            proposal.source = 0x48c8;
            stage = 2;
            expires = now + 10000;
            jumpTo = 97;
        }
        if (page == 8 && stage == 3) {
            if (parked(now) && fresh(now, kmAt, 12000) && fresh(now, hoursAt, 12000) &&
                today() == proposal.date) {
                save = true;
                writing = true;
                old = base;
                next = proposal;
            }
            stage = 0;
            jumpTo = 98;
        }
        if (page == 8 && !stage)
            jumpTo = 98;
        event = jumpTo;
        jumpTo = 0;
        for (int i = 0; i < 6; i++)
            strcpy(rows[i], "-");
        Base b = page == 8 ? proposal : base;
        if (b.gen)
            snprintf(rows[0], 40, "%04u-%02u-%02u", b.date / 10000, b.date / 100 % 100, b.date % 100);
        else
            strcpy(rows[0], "待恢复");
        if (page == 8) {
            snprintf(rows[1], 40, "%u km", b.km);
            snprintf(rows[2], 40, "%.1f h", b.ticks / 36000.);
        } else if (!state.enabled)
            strcpy(rows[4], "已暂停");
        else {
            bool k = fresh(now, kmAt, 45000), h = fresh(now, hoursAt, 20000);
            if (k)
                snprintf(rows[4], 40, "%u km", km);
            if (h)
                snprintf(rows[5], 40, "%.1f h", hours / 36000.);
            if (k && b.gen && km >= b.km)
                snprintf(rows[1], 40, "%u km", km - b.km);
            if (h && k && plausible(km, hours)) {
                double d = (hours - b.ticks) / 36000.;
                snprintf(rows[2], 40, "%.1f h", d);
                if (d && (km - b.km) / d <= 300)
                    snprintf(rows[3], 40, "%.1f km/h", (km - b.km) / d);
            } else if (h && k && b.gen)
                strcpy(rows[2], "待核对");
            if (stage == 1)
                strcpy(rows[0], "核对驻车");
            if (failedSave)
                strcpy(rows[0], "待核存储");
        }
        if (!event && !memcmp(previous, rows, sizeof rows))
            return;
        rec().event(4, now, "S %d %d %d %u %u %u %d", page, stage, event, base.gen, km, hours, failedSave);
        memcpy(previous, rows, sizeof rows);
    }
    if (save) {
        bool ok = commitBase(old, next);
        Base current = ok ? next : loadBase();
        MutexLock lock(g_dataMutex);
        writing = false;
        failedSave = !ok;
        base = current;
    }
    const char *labels[] = {"上次保养", "保养后里程", "保养后工时", "保养后均速", "总里程", "总工时"};
    const char *confirm[] = {"保养日期", "总里程", "总工时"};
    Table list;
    for (int i = 0; i < (page == 7 ? 6 : 3); i++) {
        list.cell(i, 0, page == 7 ? labels[i] : confirm[i]);
        list.cell(i, 1, rows[i]);
    }
    list.send(app, page == 7 ? 107 : 108, 2);
    if (event)
        app->triggerEvent(event);
}
