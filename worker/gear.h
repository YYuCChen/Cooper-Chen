/* Reset on every ownership change or failed sample. */
struct GearHistory { long at; int code, count; };
static int confirmed(struct GearHistory *s,long at,int code) {
    if (!code || code!=s->code || at<=s->at || (double)at-s->at>1600) s->count=0;
    s->at=at;
    s->code=code;
    if (code && s->count<3) ++s->count;
    return s->count==3;
}
