/* ---------------------------------------------------------------------------
   ui.h - screen, colors, keyboard, mouse, sound, windows and tiling
   ------------------------------------------------------------------------ */
/* palettes, 6 bits per channel, in the order of the enum above */
struct theme { const char *name; u8 c[48]; };
static const struct theme themes[] = {
 {"Lantern",  { 2,3,8, 4,6,13, 15,19,31, 27,32,43, 45,47,52, 63,62,56, 63,44,14, 30,20,8, 17,46,46, 60,22,20, 28,50,24, 22,35,60, 54,30,50, 10,14,25, 7,20,24, 7,9,18 }},
 {"Commander",{ 0,0,24, 0,0,36, 20,36,52, 30,42,54, 48,54,58, 63,63,63, 63,63,20, 0,34,40, 20,58,60, 63,24,24, 24,60,24, 30,46,63, 63,34,60, 0,18,48, 0,26,48, 0,10,30 }},
 {"Phosphor", { 0,2,0, 1,5,2, 5,20,8, 8,32,13, 14,48,20, 40,63,44, 52,63,20, 10,28,8, 16,54,24, 60,40,10, 30,63,30, 12,44,30, 36,56,20, 3,14,6, 4,20,8, 2,9,4 }},
 {"Amber",    { 3,1,0, 6,3,0, 24,13,2, 36,20,4, 52,32,6, 63,50,22, 63,58,34, 34,18,2, 54,34,4, 63,24,6, 58,52,14, 46,30,12, 60,38,20, 16,8,1, 24,12,2, 11,5,0 }},
 {"Paper",    { 44,43,39, 60,59,54, 42,40,35, 32,31,28, 14,14,16, 2,2,5, 50,16,6, 58,44,32, 8,32,40, 54,8,10, 10,36,14, 10,22,50, 44,12,38, 51,49,43, 40,50,52, 52,50,45 }},
};
#define NTHEME 5

static u16 bbseg;
static u8 alldirty = 1;
static u16 frameno;
static u16 pace = 256;                   /* 70ths of a second per frame, times 256: games run alike on any machine */

static void clip(int x, int y, int w, int h) { cx = x; cy = y; cw = w; ch = h; }
static void strw(int x, int y, const char *s, int a, int w) {      /* padded or cut to w */
    int n = slen(s), i;
    for (i = 0; i < w; i++) put(x + i, y, i < n ? (n > w && i == w - 1 ? 0xFA : s[i]) : ' ', a);
}
static void box(int x, int y, int w, int h, int a, int dbl) {
    static const char g[2][7] = { "\xDA\xBF\xC0\xD9\xC4\xB3", "\xC9\xBB\xC8\xBC\xCD\xBA" };
    const char *q = g[dbl]; int i;
    for (i = 1; i < w - 1; i++) put(x + i, y, q[4], a), put(x + i, y + h - 1, q[4], a);
    for (i = 1; i < h - 1; i++) put(x, y + i, q[5], a), put(x + w - 1, y + i, q[5], a);
    put(x, y, q[0], a); put(x + w - 1, y, q[1], a); put(x, y + h - 1, q[2], a); put(x + w - 1, y + h - 1, q[3], a);
}
/* a horizontal bar; code D6 is our seven-eighths block, so rows stay apart */
static void hbar(int x, int y, int w, u32 v, u32 max, int fg, int bg) {
    int h = max ? v * (w * 2) / max : 0, i;
    if (v && !h) h = 1;
    for (i = 0; i < w; i++, h -= 2) put(x + i, y, h >= 1 ? 0xD6 : ' ', A(fg, bg));
}

/* big text, two pixels per character cell, using the font in the video ROM */
static u16 fontseg, fontoff;
static void bigtext(int x, int y, const char *s, int fg, int fg2, int bg, int step) {
    int i, j;
    for (; *s; s++, x += step) for (j = 0; j < 4; j++) {
        u8 t = peekb(fontseg, fontoff + (u8)*s * 8 + j * 2), b = peekb(fontseg, fontoff + (u8)*s * 8 + j * 2 + 1);
        int c = j < 2 ? fg : fg2;
        for (i = 0; i < 8; i++, t <<= 1, b <<= 1) {
            int k = (t >> 7) << 1 | b >> 7;
            if (k) put(x + i, y + j, k == 3 ? 0xDB : k == 2 ? 0xDF : 0xDC, A(c, bg));
        }
    }
}

/* ---- video set-up ---- */
static void setpalette(void) {
    int i; const u8 *c = themes[cfg.theme].c;
    for (i = 0; i < 16; i++) { R.bx = i << 8 | i; bios(0x10, 0x1000); }
    outb(0x3C8, 0); for (i = 0; i < 48; i++) outb(0x3C9, c[i]);
}
/* 100 columns: same clock and timing as normal text, but characters are 8 dots
   wide instead of 9 and the picture runs a little further into the border.
   800x400 pixels, so a 1600x800 window shows every pixel as an exact 2x2. */
static void widemode(void) {
    static const u8 h[6] = { 107, 99, 100, 0x8F, 101, 0x8D }; int i;
    outb(0x3C4, 1); outb(0x3C5, inb(0x3C5) | 1);
    outb(0x3D4, 0x11); outb(0x3D5, inb(0x3D5) & 0x7F);
    for (i = 0; i < 6; i++) { outb(0x3D4, i); outb(0x3D5, h[i]); }
    outb(0x3D4, 0x13); outb(0x3D5, 50);
    inb(0x3DA); outb(0x3C0, 0x33); outb(0x3C0, 0); inb(0x3DA);
    setfs(0x40); *(FS u16 *)0x4A = 100;
}
static void videoinit(void) {
    static u8 g[7 * 16]; int i, j, h = (cfg.size & 1) ? 8 : 16;
    bios(0x10, 3);
    if (cfg.size & 1) { R.bx = 0; bios(0x10, 0x1112); }
    SW = cfg.size & 2 ? 100 : 80;
    SH = (cfg.size & 1) ? 50 : 25;
    for (i = 0; i < 7; i++) for (j = 0; j < h; j++) g[i * h + j] = j >= h - (i + 1) * h / 8 ? 0xFF : 0;
    R.bx = h << 8; R.cx = 7; R.dx = 0xD0; R.bp = (u32)g; bios(0x10, 0x1100);   /* codes D0-D6: eighth blocks.  C0-DF join up when characters are 9 dots wide */
    R.bx = 0; bios(0x10, 0x1003);                                          /* 16 backgrounds, no blink */
    R.cx = 0x2000; bios(0x10, 0x0100);                                     /* hide the cursor */
    R.bx = 0x0300; R.ds = R.es = myseg(); R.ax = 0x1130; intr(0x10, &R);
    fontseg = R.es; fontoff = R.bp; R.es = 0;
    if (cfg.size & 2) widemode();
    setpalette(); alldirty = 1;
    setfs(0xB800); ffill(0, 0, 100 * 50 * 2);
}

/* ---- mouse ---- */
static u8 mhave, mdown, mhit, mrel, mshow;
static u8 mfirst; static u16 mlastt; static u8 mlx, mly;
static void mouseinit(void) {
    bios(0x33, 0); mhave = (u16)R.ax == 0xFFFF; mfirst = 1;
    if (mhave) { R.cx = 0; R.dx = SW * 8 - 1; bios(0x33, 7); R.cx = 0; R.dx = SH * 8 - 1; bios(0x33, 8); }
}
static void mousepoll(void) {
    u8 b, x, y, tap;
    mhit = mrel = 0; if (!mhave) return;
    bios(0x33, 3); b = R.bx & 1; x = (R.cx & 0xFFFF) >> 3; y = (R.dx & 0xFFFF) >> 3;
    if (x >= SW) x = SW - 1;
    if (y >= SH) y = SH - 1;
    if ((x != mx || y != my) && !mfirst) mshow = 1;
    mfirst = 0;
    mx = x; my = y;
    R.bx = 0; bios(0x33, 5); tap = (R.bx & 0xFFFF) != 0 && !mdown;          /* catches clicks quicker than a frame */
    if ((b || tap) && !mdown) {
        u16 t = ticks(); mhit = 1; mshow = 1;
        mdouble = (u16)(t - mlastt) < 9 && mlx == x && mly == y; mlastt = t; mlx = x; mly = y;
    }
    if (!b && (mdown || tap)) mrel = 1;
    mdown = b;
}

static void flush(void) {
    int i, n = SW * SH; u16 sv = 0; GS u16 *mc = BB + my * SW + mx;
    if (mshow) { sv = *mc; *mc = (sv & 0xFF) | A(BG, ACC) << 8; }
    setfs(0xB800);
    asm volatile("pushw %%ds\n pushw %%es\n pushw %%gs\n popw %%ds\n pushw %%fs\n popw %%es\n xorl %%esi,%%esi\n xorl %%edi,%%edi\n"
        "1: addr32 repe cmpsl\n je 2f\n movl -4(%%esi),%%eax\n movl %%eax,%%es:-4(%%edi)\n testl %%ecx,%%ecx\n jnz 1b\n2:\n popw %%es\n popw %%ds"
        : "=c"(i) : "0"(n / 2) : "eax", "esi", "edi", "memory", "cc");
    if (mshow) *mc = sv;
}

/* ---- sound ----
   The PC speaker is only ever on or off, so it can't play softly.  An AdLib
   (every DOSBox has one) can: quiet sine notes that fade by themselves.
   Without one we fall back to short, low speaker ticks. */
static u8 sndleft, adlib, voice; static u16 lastnote;
static void opl(u8 r, u8 v) { int i; outb(0x388, r); for (i = 0; i < 6; i++) inb(0x388); outb(0x389, v); for (i = 0; i < 35; i++) inb(0x388); }
static void sndinit(void) {
    int i, a, b; static const u8 op[3] = { 0, 1, 2 };
    opl(4, 0x60); opl(4, 0x80); a = inb(0x388); opl(2, 0xFF); opl(4, 0x21); for (i = 0; i < 400; i++) inb(0x388);
    b = inb(0x388); opl(4, 0x60); opl(4, 0x80); adlib = !(a & 0xE0) && (b & 0xE0) == 0xC0; if (!adlib) return;
    opl(1, 0x20); opl(0xBD, 0);
    for (i = 0; i < 3; i++) {                 /* a rounded, wooden pluck */
        opl(0x20 + op[i], 0x01); opl(0x40 + op[i], 46); opl(0x60 + op[i], 0xA6); opl(0x80 + op[i], 0xF6); opl(0xE0 + op[i], 0);
        opl(0x23 + op[i], 0x01); opl(0x43 + op[i], 20); opl(0x63 + op[i], 0x95); opl(0x83 + op[i], 0xF5); opl(0xE3 + op[i], 0);
        opl(0xC0 + i, 0);
    }
}
static void sndoff(void) { int i; outb(0x61, inb(0x61) & 0xFC); sndleft = 0; if (adlib) for (i = 0; i < 3; i++) opl(0xB0 + i, 0); }
static void snd(u16 f, u8 frames) {
    u32 d; int o = 3; if (!cfg.sound) return;
    if (adlib) {
        while ((d = ((u32)f << (20 - o)) / 49716) > 1023) o++;
        voice = (voice + 1) % 3; opl(0xB0 + voice, 0); opl(0xA0 + voice, d); opl(0xB0 + voice, 0x20 | o << 2 | d >> 8); return;
    }
    d = 1193182 / f; outb(0x43, 0xB6); outb(0x42, d); outb(0x42, d >> 8); outb(0x61, inb(0x61) | 3); sndleft = 1; (void)frames;
}
/* n of max picks a note from a five-note scale, so any order sounds all right */
static void note(int n, int max) {
    static const u16 sc[11] = { 147, 165, 196, 220, 262, 294, 330, 392, 440, 523, 587 };
    static u8 last; u16 gap = frameno - lastnote; n = n * 11 / max;
    if (gap < 9 || (n == last && gap < 90)) return;          /* never hurried, never hammering one note */
    lastnote = frameno; last = n; snd(sc[n], 1);
}

/* ---- keyboard ---- */
#define ALT(c) (0x100 | altscan[(c) - 'A'])
static const u8 altscan[26] = { 0x1E,0x30,0x2E,0x20,0x12,0x21,0x22,0x23,0x17,0x24,0x25,0x26,0x32,0x31,0x18,0x19,0x10,0x13,0x1F,0x14,0x16,0x2F,0x11,0x2D,0x15,0x2C };
static int getkey(void) {
    u8 al;
    bios(0x16, 0x1100); if (R.flags & 0x40) return 0;
    bios(0x16, 0x1000); al = R.ax;
    if (al == 0 || al == 0xE0) return 0x100 | ((R.ax >> 8) & 0xFF);
    return al;
}
static int shifted(void) { return peekb(0x40, 0x17) & 3; }

/* ------------------------------------------------------------------------
   windows
   --------------------------------------------------------------------- */
static struct node nodes[MAXW * 2];
static s8 root[NWS], focus[NWS]; static u8 full[NWS], ws, splitnext;     /* splitnext: 0 auto, 1 beside, 2 below */
static u8 mode;                                                          /* 0 normal, 1 resize, 2 move */
static char toast[78]; static u16 toastt;
static void (*overlay)(void);

static void say(const char *f, ...) { va_list v; va_start(v, f); vfmt(toast, f, v); va_end(v); toastt = 200; alldirty = 1; }
static struct win *fw(void) { return focus[ws] < 0 ? 0 : &wins[focus[ws]]; }
static int widx(struct win *w) { return w - wins; }

static int visible(struct win *w) { return w->used && w->ws == ws && (!full[ws] || widx(w) == focus[ws]); }
static int leafof(int win) { int i; for (i = 0; i < MAXW * 2; i++) if (nodes[i].used && nodes[i].win == win) return i; return -1; }
static int newnode(void) {
    int i; for (i = 0; i < MAXW * 2; i++) if (!nodes[i].used) {
        nodes[i].used = 1; nodes[i].par = nodes[i].a = nodes[i].b = nodes[i].win = -1; nodes[i].ratio = 50; return i; }
    return -1;
}
static void layout(int n, int x, int y, int w, int h) {
    struct node *q = &nodes[n]; int k;
    q->x = x; q->y = y; q->w = w; q->h = h;
    if (q->win >= 0) {
        struct win *v = &wins[q->win];
        if (full[v->ws] && focus[v->ws] == q->win) x = 0, y = 1, w = SW, h = SH - 2;
        v->x = x; v->y = y; v->w = w; v->h = h; v->dirty = 1;
        return;
    }
    if (!q->dir) { k = (w * q->ratio + 50) / 100; if (k < 10) k = 10; if (k > w - 10) k = w - 10; layout(q->a, x, y, k, h); layout(q->b, x + k, y, w - k, h); }
    else { k = (h * q->ratio + 50) / 100; if (k < 4) k = 4; if (k > h - 4) k = h - 4; layout(q->a, x, y, w, k); layout(q->b, x, y + k, w, h - k); }
}
static void relayout(void) { int i; for (i = 0; i < NWS; i++) if (root[i] >= 0) layout(root[i], 0, 1, SW, SH - 2); alldirty = 1; }
static void setfocus(int i) { if (i >= 0) { focus[ws] = i; if (full[ws]) relayout(); } alldirty = 1; }
static void gows(int n) { ws = n; mode = 0; alldirty = 1; }

static struct win *attach(int app) {          /* new window, split off the focused one */
    int i, l, n, s, dir, t; struct win *w; struct node *q;
    for (i = 0; i < MAXW && wins[i].used; i++);
    if (i == MAXW) { say("That's %d windows already. Close one first (F4).", MAXW); return 0; }
    full[ws] = 0; relayout();
    for (t = 0; root[ws] >= 0; t++) {        /* the focused window, else the biggest one, else an empty desktop */
        static const u8 comfy[NAPP][2] = { { 34, 9 }, { 40, 14 }, { 30, 8 }, { 24, 7 }, { 24, 7 }, { 30, 10 }, { 34, 9 }, { 36, 13 }, { 38, 10 }, { 40, 10 } };
        int mw = splitnext ? 20 : comfy[app][0], mh = splitnext ? 6 : comfy[app][1], big = 0;
        l = leafof(focus[ws]);
        if (t & 1) for (n = 0; n < MAXW; n++) if (wins[n].used && wins[n].ws == ws && wins[n].w * wins[n].h > big) big = wins[n].w * wins[n].h, l = leafof(n);
        q = &nodes[l]; dir = splitnext ? splitnext - 1 : q->w * 9 < q->h * 18;
        if (dir ? q->h / 2 < mh || q->w < mw : q->w / 2 < mw || q->h < mh) dir = !dir;
        if (!(dir ? q->h / 2 < mh || q->w < mw : q->w / 2 < mw || q->h < mh)) goto ok;
        if (!(t & 1)) continue;
        for (n = 0; n < NWS && root[n] >= 0; n++);
        if (n == NWS) { say("No room left. Close a window first (F4)."); return 0; }
        say("Opened on desktop %d, where there's room. Alt+%d goes back.", n + 1, ws + 1);
        ws = n;
    }
ok: w = &wins[i]; memset(w, 0, sizeof *w); w->used = 1; w->app = app; w->ws = ws;
    n = newnode(); nodes[n].win = i;
    if (root[ws] < 0) root[ws] = n;
    else {
        s = newnode(); nodes[s].dir = dir; nodes[s].par = nodes[l].par;
        if (nodes[s].par < 0) root[ws] = s;
        else if (nodes[(int)nodes[s].par].a == l) nodes[(int)nodes[s].par].a = s; else nodes[(int)nodes[s].par].b = s;
        nodes[s].a = l; nodes[s].b = n; nodes[l].par = nodes[n].par = s;
    }
    focus[ws] = i; splitnext = 0; mode = 0; relayout(); return w;
}
static int firstleaf(int n) { while (nodes[n].win < 0) n = nodes[n].a; return nodes[n].win; }
static void detach(struct win *w) {
    int l = leafof(widx(w)), p = nodes[l].par, s, g, k = w->ws;
    nodes[l].used = 0; full[k] = 0;
    if (p < 0) { root[k] = -1; focus[k] = -1; }
    else {
        s = nodes[p].a == l ? nodes[p].b : nodes[p].a; g = nodes[p].par; nodes[p].used = 0; nodes[s].par = g;
        if (g < 0) root[k] = s; else if (nodes[g].a == p) nodes[g].a = s; else nodes[g].b = s;
        if (focus[k] == widx(w)) focus[k] = firstleaf(s);
    }
    w->used = 0; relayout();
}
/* nearest window in a direction: 0 left, 1 right, 2 up, 3 down */
static int neighbour(int d) {
    struct win *f = fw(), *w; int i, best = -1, bd = 9999, o, v; if (!f || full[ws]) return -1;
    for (i = 0; i < MAXW; i++) {
        w = &wins[i]; if (!w->used || w->ws != ws || w == f) continue;
        if (d < 2) { if (d ? w->x < f->x + f->w : w->x + w->w > f->x) continue;
            v = d ? w->x - f->x - f->w : f->x - w->x - w->w;
            o = f->y + f->h / 2 < w->y ? w->y - f->y - f->h / 2 : f->y + f->h / 2 >= w->y + w->h ? f->y + f->h / 2 - w->y - w->h + 1 : 0;
        } else { if (d & 1 ? w->y < f->y + f->h : w->y + w->h > f->y) continue;
            v = d & 1 ? w->y - f->y - f->h : f->y - w->y - w->h;
            o = f->x + f->w / 2 < w->x ? w->x - f->x - f->w / 2 : f->x + f->w / 2 >= w->x + w->w ? f->x + f->w / 2 - w->x - w->w + 1 : 0;
        }
        v = v * 16 + o; if (v < bd) bd = v, best = i;
    }
    return best;
}
static void movefocus(int d) { int i = neighbour(d); if (i >= 0) setfocus(i); }
static void swapwin(int d) {
    int i = neighbour(d), a, b; if (i < 0) return;
    a = leafof(focus[ws]); b = leafof(i); nodes[a].win = i; nodes[b].win = focus[ws]; relayout();
}
static void resize(int d) {                   /* push the nearest divider */
    int n = full[ws] || focus[ws] < 0 ? -1 : leafof(focus[ws]), r;
    while (n >= 0 && (n = nodes[n].par) >= 0) if (nodes[n].dir == (d >> 1)) {
        r = nodes[n].ratio + (d & 1 ? 4 : -4); if (r >= 12 && r <= 88) nodes[n].ratio = r;
        relayout(); return;
    }
}
static void cycle(int step) {
    int i = focus[ws], k; if (i < 0) return;
    for (k = 0; k < MAXW; k++) { i = (i + step + MAXW) % MAXW; if (wins[i].used && wins[i].ws == ws) { setfocus(i); return; } }
}
static void sendto(int n) {                   /* move the focused window to another desktop */
    struct win *w = fw(), sv; int l, i, d; if (!w || n == ws) return;
    i = widx(w); detach(w); w->used = 1; w->ws = n; w->zone = 0; (void)sv;
    l = newnode(); nodes[l].win = i;
    if (root[n] < 0) root[n] = l;
    else { int s = newnode(), o = root[n]; d = nodes[o].win < 0 && !nodes[o].dir; nodes[s].dir = d; nodes[s].a = o; nodes[s].b = l; nodes[o].par = nodes[l].par = s; root[n] = s; }
    focus[n] = i; full[n] = 0; relayout(); say("Sent to desktop %d. Alt+%d takes you there.", n + 1, n + 1);
}

/* ---- text buttons ---- */
static struct win *cur;                       /* window being drawn */
static u8 bx, by;
static int isfocused(struct win *w) { return !overlay && focus[ws] == widx(w); }
static int drawbtn(int x, int y, const char *s, int sel, int on, char *hot) {     /* '&' marks the hot letter */
    int a = sel ? A(BG, ACC) : on ? A(BRIGHT, BTN) : A(TEXT, BTN);
    put(x++, y, ' ', a);
    for (; *s; s++) {
        if (*s == '&') { s++; if (hot) *hot = up(*s); put(x++, y, *s, sel ? a : A(ACC, BTN)); }
        else put(x++, y, *s, a);
    }
    put(x++, y, ' ', a); return x;
}
static void btnstart(void) { bx = by = 0; cur->nb = 0; fill(0, 0, cw, 1, ' ', A(TEXT, PANEL)); }
static void btn(int id, const char *s) {
    struct btn *b = &cur->b[cur->nb]; int w = 2; const char *p;
    for (p = s; *p; p++) if (*p != '&') w++;
    if (bx && bx + w > cw) { bx = 0; by++; fill(0, by, cw, 1, ' ', A(TEXT, PANEL)); }
    b->x = bx; b->y = by; b->w = w; b->id = id; b->hot = 0;
    drawbtn(bx, by, s, isfocused(cur) && cur->zone && cur->bsel == cur->nb, 0, &b->hot);
    bx += w + 1; cur->nb++;
}
static void btnend(void) { cur->btop = by + 1; if (cur->bsel >= cur->nb) cur->bsel = 0; }

/* list helper: keep sel on screen */
static void keepvis(u16 sel, u16 *top, int rows) {
    if (rows < 1) rows = 1;
    if (sel < *top) *top = sel;
    if (sel >= *top + rows) *top = sel - rows + 1;
}
static int listkey(int k, u16 *sel, int n, int page) {
    int s = *sel; if (!n) return 0;
    if (k == K_UP) { if (!s) return 0; s--; }
    else if (k == K_DN) s++;
    else if (k == K_PGUP) s -= page; else if (k == K_PGDN) s += page;
    else if (k == K_HOME) s = 0; else if (k == K_END) s = n - 1; else return 0;
    if (s < 0) s = 0;
    if (s >= n) s = n - 1;
    *sel = s; return 1;
}

/* provided by the programs */
static const char *const appname[NAPP] = { "Files", "Sorter", "Editor", "Clock", "Fireflies", "Snake", "Welcome", "Bricks", "Nightjar", "Prompt" };
static void app_title(struct win *w, char *t);
static void app_draw(struct win *w);
static void app_tick(struct win *w);

static void drawwin(struct win *w) {
    int f = isfocused(w), a = A(f ? (mode ? PINK : ACC) : LINE, PANEL), n; char t[100];
    cur = w; w->dirty = 0;
    clip(w->x, w->y, w->w, w->h); box(0, 0, w->w, w->h, a, 0);
    app_title(w, t); n = w->w - 8; if (slen(t) > n) t[n > 0 ? n : 0] = 0;
    strf(1, 0, f ? A(BG, mode ? PINK : ACC) : A(DIM, PANEL), " %s ", t);
    str(w->w - 4, 0, "[x]", f ? A(ACC, PANEL) : A(LINE, PANEL));
    clip(w->x + 1, w->y + 1, w->w - 2, w->h - 2);
    app_draw(w);
}

/* The time comes from the PC's clock chip, which DOSBox keeps equal to the real
   computer's local time (time zone, daylight saving and all).  DOS's own time
   is only counted from start-up and can drift, so it is the fallback. */
static int bcd(u32 v) { v &= 0xFF; return (v >> 4) * 10 + (v & 15); }
static void gettime(void) {
    R.flags = 0; bios(0x1A, 0x0200);
    if (!(R.flags & 1) && bcd(R.cx >> 8) < 24 && bcd(R.cx) < 60) {
        now.h = bcd(R.cx >> 8); now.m = bcd(R.cx); now.s = bcd(R.dx >> 8);
        bios(0x1A, 0x0400);
        if (!(R.flags & 1) && bcd(R.dx >> 8) - 1u < 12 && bcd(R.dx) - 1u < 31) { now.y = bcd(R.cx >> 8) * 100 + bcd(R.cx); now.mo = bcd(R.dx >> 8); now.d = bcd(R.dx); return; }
    } else { dos(0x2C00); now.h = R.cx >> 8; now.m = R.cx; now.s = R.dx >> 8; }
    dos(0x2A00); now.y = R.cx; now.mo = R.dx >> 8; now.d = R.dx;
}
static int hour12(void) { return now.h % 12 ? now.h % 12 : 12; }
static const char *ampm(void) { return now.h < 12 ? "AM" : "PM"; }

static const char *const fkeys[10] = { "Help", "Open", "Full", "Close", "Resize", "Next", "Move", "Theme", "Size", "Menu" };
static u8 fkx[11], wsx[NWS], lastmin = 99;
static void drawbars(void) {
    int i, x, k; char b[8]; struct win *f = fw();
    clip(0, 0, SW, SH);
    fill(0, 0, SW, 1, ' ', A(DIM, BAR));
    str(0, 0, " \xF0 LANTERN ", A(BG, ACC));
    for (i = 0, x = 12; i < NWS; i++, x += 4) { wsx[i] = x; fmt(b, " %d ", i + 1); str(x, 0, b, i == ws ? A(BRIGHT, ACCD) : root[i] >= 0 ? A(TEXT, BAR) : A(LINE, BAR)); }
    if (mode) str(x + 1, 0, mode == 1 ? " RESIZE: arrows, then Enter " : " MOVE: arrows, then Enter ", A(BG, PINK));
    else if (full[ws]) str(x + 1, 0, " FULL SCREEN ", A(BG, TEAL));
    else if (f) str(x + 1, 0, appname[f->app], A(DIM, BAR));
    gettime(); lastmin = now.m;
    strf(SW - 19, 0, A(DIM, BAR), "%3uK free", memfree());
    strf(SW - 9, 0, A(BRIGHT, BAR), "%2d:%02d %s", hour12(), now.m, ampm());
    fill(0, SH - 1, SW, 1, ' ', A(DIM, BAR));
    if (toastt) { str(1, SH - 1, toast, A(ACC, BAR)); return; }
    for (i = 0, x = 0; i < 10; i++) {
        fkx[i] = x; k = strf(x, SH - 1, A(ACC, BAR), "F%d", i + 1);
        k = str(k, SH - 1, fkeys[i], A(TEXT, BTN)); x = k + 1;
    }
    fkx[10] = x;
}
static u16 wallt;
static void drawwall(void) {
    static const u8 px[9] = { 9, 22, 35, 51, 64, 73, 15, 44, 60 }, py[9] = { 3, 7, 2, 5, 8, 3, 17, 19, 16 }; int i, y = SH / 2 - 7;
    clip(0, 1, SW, SH - 2); fill(0, 0, SW, SH, ' ', A(TEXT, BG));
    for (i = 0; i < 9; i++) { int g = (wallt / 12 + i * 5) % 17; put(px[i] * SW / 80 + (wallt / 40 + i) % 5, py[i] * (SH - 3) / 22 + (wallt / 55 + i * 3) % 3, g < 2 ? 0x0F : 0xFA, A(g < 3 ? ACC : g < 5 ? ACCD : LINE, BG)); }
    clip(SW / 2 - 40, 1, 80, SH - 2);
    bigtext(12, y, "LANTERN", ACC, ACCD, BG, 8);
    str(25, y + 5, "a small desktop for a big old DOS", A(DIM, BG));
    str(29, y + 8, "Press F2 to open something", A(TEXT, BG)); str(29, y + 9, "or F1 if you'd like a tour", A(TEXT, BG));
}
static void drawall(void) {
    int i;
    if (alldirty) {
        drawbars(); if (root[ws] < 0) drawwall();
        for (i = 0; i < MAXW; i++) if (visible(&wins[i])) drawwin(&wins[i]);
        if (overlay) overlay();
        alldirty = 0; return;
    }
    if (root[ws] < 0 && !overlay && wallt % 8 == 0) drawwall();
    for (i = 0, ch = 0; i < MAXW; i++) if (wins[i].dirty && visible(&wins[i])) { drawwin(&wins[i]); ch = 1; }
    if (overlay && ch) overlay();
}

/* one frame: programs run, the screen updates, and we return a key if there is one */
static int pump(void) {
    int i; u16 t0 = ticks();
    drawall(); flush();
    while ((inb(0x3DA) & 8) && (u16)(ticks() - t0) < 2);
    while (!(inb(0x3DA) & 8) && (u16)(ticks() - t0) < 2);
    frameno++; wallt++;
    { static u16 pt, pf; u16 d = ticks() - pt; if (d >= 18) { u16 n = frameno - pf; pace = d > 40 || !n ? 256 : 70 * 256UL * 10 * d / (182UL * n); if (pace > 1024) pace = 1024; pt += d; pf = frameno; } }
    if (sndleft && !--sndleft) outb(0x61, inb(0x61) & 0xFC);
    if (toastt && !--toastt) alldirty = 1;
    if (!(frameno & 63)) { gettime(); if (now.m != lastmin) alldirty = 1; }
    for (i = 0; i < MAXW; i++) if (wins[i].used) app_tick(&wins[i]);
    mousepoll();
    return getkey();
}

/* ------------------------------------------------------------------------
   pop-ups.  dialog() shows text, an optional input line and text buttons,
   and returns the chosen button (or -1 for Esc).
   --------------------------------------------------------------------- */
static struct { const char *title, *text, *btns; char *in; u8 max, sel, x, y, w, h, n, zone, bx[4], bw[4], by; char hot[4]; int len, cur; u8 fresh; } D;
static void shadow(int x, int y, int w, int h) {
    int i; clip(0, 0, SW, SH);
    for (i = 1; i <= h; i++) if (y + i < SH) {
        if (x + w < SW) BB[(y + i) * SW + x + w] = (BB[(y + i) * SW + x + w] & 0xFF) | A(LINE, BG) << 8;
        if (x + w + 1 < SW) BB[(y + i) * SW + x + w + 1] = (BB[(y + i) * SW + x + w + 1] & 0xFF) | A(LINE, BG) << 8;
    }
    for (i = 2; i < w; i++) if (y + h < SH) BB[(y + h) * SW + x + i] = (BB[(y + h) * SW + x + i] & 0xFF) | A(LINE, BG) << 8;
}
static void drawdialog(void) {
    const char *s; int x, y, i, tw = slen(D.title) + 6, l = 0, lines = 1, bw = 0; char b[24];
    for (s = D.text; *s; s++) if (*s == '\n') lines++, l = 0; else if (++l > tw) tw = l;
    D.n = 0; for (s = D.btns, l = 0; ; s++) { if (*s == '|' || !*s) { D.bw[D.n++] = l + 2; bw += l + 3; l = 0; if (!*s) break; } else if (*s != '&') l++; }
    if (bw > tw) tw = bw;
    if (D.in && tw < 48) tw = 48;
    D.w = tw + 6; D.h = lines + 5 + (D.in ? 2 : 0); D.x = (SW - D.w) / 2; D.y = (SH - D.h) / 2;
    shadow(D.x, D.y, D.w, D.h); clip(D.x, D.y, D.w, D.h);
    fill(0, 0, D.w, D.h, ' ', A(TEXT, BAR)); box(0, 0, D.w, D.h, A(ACC, BAR), 1);
    strf(2, 0, A(BG, ACC), " %s ", D.title);
    for (s = D.text, x = 3, y = 2; *s; s++) if (*s == '\n') x = 3, y++; else put(x++, y, *s, A(TEXT, BAR));
    y += 2;
    if (D.in) {
        int o = D.cur > D.w - 8 ? D.cur - (D.w - 8) : 0;
        for (i = 0; i < D.w - 6; i++) put(3 + i, y - 1, i + o < D.len ? D.in[i + o] : ' ', i + o == D.cur && !D.zone ? A(BG, ACC) : D.fresh && i + o < D.len ? A(BG, TEAL) : A(BRIGHT, BTN));
        y += 1;
    }
    D.by = y; x = (D.w - bw + 1) / 2;
    for (s = D.btns, i = 0; i < D.n; i++) {
        l = 0; while (*s && *s != '|') b[l++] = *s++;
        b[l] = 0; s++; D.bx[i] = x; D.hot[i] = 0;
        x = drawbtn(x, y, b, D.sel == i && (D.zone || !D.in), 0, &D.hot[i]) + 1;
    }
}
static int dialog(const char *title, const char *text, const char *btns, char *in, int max) {
    int k, i, r = -2; void (*old)(void) = overlay;
    D.title = title; D.text = text; D.btns = btns; D.in = in; D.max = max; D.sel = 0; D.zone = in ? 0 : 1;
    if (in) D.len = D.cur = slen(in);
    overlay = drawdialog; alldirty = 1;
    while (r == -2) {
        k = pump();
        if (mhit) {
            for (i = 0; i < D.n; i++) if (my == D.y + D.by && mx >= D.x + D.bx[i] && mx < D.x + D.bx[i] + D.bw[i]) r = i;
        }
        if (!k) continue;
        alldirty = 1;
        if (D.fresh && !D.zone && k != K_ESC && k != K_ENTER && k != K_TAB && k != K_DN) { if ((k > 31 && k < 256) || k == K_BS || k == K_DEL) in[D.len = D.cur = 0] = 0; D.fresh = 0; }
        if (k == K_ESC) r = -1;
        else if (k == K_ENTER) r = D.sel;
        else if (k == K_TAB || k == K_STAB) { if (in && !D.zone) D.zone = 1, D.sel = 0; else if (in && D.sel == D.n - 1) D.zone = 0, D.sel = 0; else D.sel = (D.sel + 1) % D.n; }
        else if (D.zone && (k == K_LT || k == K_RT)) D.sel = (D.sel + (k == K_RT ? 1 : D.n - 1)) % D.n;
        else if (in && k == K_DN) D.zone = 1;
        else if (in && k == K_UP) D.zone = 0, D.sel = 0;
        else if (in && !D.zone) {
            if (k == K_LT) { if (D.cur) D.cur--; }
            else if (k == K_RT) { if (D.cur < D.len) D.cur++; }
            else if (k == K_HOME) D.cur = 0; else if (k == K_END) D.cur = D.len;
            else if ((k == K_BS && D.cur) || (k == K_DEL && D.cur < D.len)) {
                if (k == K_BS) D.cur--;
                for (i = D.cur; i < D.len; i++) in[i] = in[i + 1];
                D.len--;
            } else if (k > 31 && k < 256 && D.len < max) { for (i = ++D.len; i > D.cur; i--) in[i] = in[i - 1]; in[D.cur++] = k; }
        } else if (k < 256) for (i = 0; i < D.n; i++) if (D.hot[i] && up(k) == D.hot[i]) r = i;
    }
    overlay = old; alldirty = 1; D.fresh = 0; return r;
}
static void alert(const char *t, const char *s) { dialog(t, s, "&OK", 0, 0); }
static int confirm(const char *t, const char *yes) { char b[40]; fmt(b, "%s|&Cancel", yes); return dialog(t, dtext, b, 0, 0) == 0; }
