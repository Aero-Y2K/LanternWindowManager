/* ---------------------------------------------------------------------------
   apps.h - the other programs: files, editor, clock, fireflies, snake, bricks, welcome
   ------------------------------------------------------------------------ */
static struct win *openfiles(const char *path), *opensort(const char *path, int deck), *openedit(const char *path), *opennight(const char *path);
static void openwith(const char *path);
static void runprog(const char *dir, const char *name), rescan(const char *dir);
static const char *const mon[12] = { "January","February","March","April","May","June","July","August","September","October","November","December" };

/* ---- a list to pick from, with type-to-filter.  Used for every menu ---- */
static struct { const char *title; const char *(*item)(int); int n, sel, x, y, w, h, vis, drop, dx, dy; u8 map[24]; char filt[12]; } P;
static void drawpick(void) {
    int i, w = slen(P.title) + 6; const char *s; char k[4];
    for (i = P.vis = 0; i < P.n; i++) { s = P.item(i); if (slen(s) + 8 > w) w = slen(s) + 8; if (isub(s, P.filt)) P.map[P.vis++] = i; }
    if (P.sel >= P.vis) P.sel = P.vis ? P.vis - 1 : 0;
    P.w = w; P.h = P.n + 4; P.x = (SW - w) / 2; P.y = (SH - P.h) / 2; if (P.y < 0) P.y = 0;
    if (P.drop) { P.x = P.dx + w > SW ? SW - w : P.dx; P.y = P.dy + P.h > SH ? SH - P.h : P.dy; if (P.y < 0) P.y = 0; }
    shadow(P.x, P.y, P.w, P.h); clip(P.x, P.y, P.w, P.h); fill(0, 0, P.w, P.h, ' ', A(TEXT, BAR)); box(0, 0, P.w, P.h, A(ACC, BAR), 1);
    strf(2, 0, A(BG, ACC), " %s ", P.title);
    for (i = 0; i < P.vis; i++) {
        int on = i == P.sel; fill(2, i + 1, P.w - 4, 1, ' ', on ? A(BG, ACC) : A(TEXT, BAR));
        str(4, i + 1, P.item(P.map[i]), on ? A(BG, ACC) : A(TEXT, BAR)); if (on) put(2, i + 1, 0x10, A(BG, ACC));
    }
    k[0] = 0; (void)k;
    if (P.filt[0]) strf(3, P.h - 2, A(ACC, BAR), "find: %s_", P.filt); else str(3, P.h - 2, "\x18\x19 Enter, or type", A(LINE, BAR));
}
static int pick(const char *title, const char *(*item)(int), int n, int sel) {        /* -1 is Esc; a dropped menu also gives -2, -3 and -4: see xmenu */
    int k, r = -9, l; void (*old)(void) = overlay;
    P.title = title; P.item = item; P.n = n; P.sel = sel; P.filt[0] = 0; overlay = drawpick; alldirty = 1;
    while (r == -9) {
        k = pump();
        if (mhit) {
            if (P.drop && my == P.dy - 1) r = -4;
            else if (mx < P.x || mx >= P.x + P.w || my < P.y || my >= P.y + P.h) r = -1;
            else if (my > P.y && my <= P.y + P.vis) r = P.map[my - P.y - 1];
        }
        if (!k) continue;
        alldirty = 1; l = slen(P.filt);
        if (k == K_ESC) r = -1;
        else if (k == K_ENTER) { if (P.vis) r = P.map[P.sel]; }
        else if (k == K_UP || k == K_STAB) P.sel = P.sel ? P.sel - 1 : P.vis - 1;
        else if (k == K_DN || k == K_TAB) P.sel = P.sel + 1 < P.vis ? P.sel + 1 : 0;
        else if (k == K_HOME) P.sel = 0; else if (k == K_END) P.sel = P.vis - 1;
        else if (P.drop && (k == K_LT || k == K_RT)) r = k == K_LT ? -2 : -3;
        else if (k == K_BS) { if (l) P.filt[l - 1] = 0; }
        else if (k > 31 && k < 127 && l < 10) { P.filt[l] = k; P.filt[l + 1] = 0; P.sel = 0; }
    }
    overlay = old; alldirty = 1; return r;
}

/* ------------------------------------------------------------------ files */
#define FORD 9600
#define FILEPARAS 650
static int fidx(struct win *w, int i) { setfs(w->seg); return *(FS u16 *)(FORD + i * 2); }
static int frank(struct frec *r) { return r->attr == 0xFF ? 3 : r->name[0] == '.' ? 0 : r->attr & 16 ? 1 : 2; }
static void fadd(struct win *w, struct frec *r) {
    struct files *f = &w->u.f; struct frec q; int lo = 0, hi = f->n, m, c; if (f->n >= MAXD) return;
    while (lo < hi) { m = (lo + hi) / 2; getrec(w, fidx(w, m), &q); c = frank(r) - frank(&q); if (!c) c = icmp(r->name, q.name); if (c < 0) hi = m; else lo = m + 1; }
    setfs(w->seg); fmove(FORD + lo * 2 + 2, FORD + lo * 2, (f->n - lo) * 2); *(FS u16 *)(FORD + lo * 2) = f->n; putrec(w, f->n++, r);
}
static void filesload(struct win *w) {
    struct files *f = &w->u.f; struct frec r; char p[90]; int ok, i; u16 sel = f->sel; char was[14];
    was[0] = 0; if (f->n) { getrec(w, fidx(w, sel < f->n ? sel : 0), &r); if (sel) scpy(was, r.name); }
    f->n = 0; fmt(p, "%s*.*", f->path);
    for (ok = findfirst(p, 0x31); ok; ok = findnext()) {
        dtarec(&r); if (r.attr & 8 || !icmp(r.name, ".") || (isub(r.name, "LANTERN.") && !isub(r.name, ".EXE"))) continue;     /* our own notes to ourselves */
        if (slen(f->path) < 4 && r.name[0] == '.') continue;
        fadd(w, &r);
    }
    if (slen(f->path) < 4) for (i = 2; i < 26; i++) if (i + 'A' != up(f->path[0])) {      /* at the top: list the other drives */
        R.dx = i + 1; dos(0x3600); if ((u16)R.ax == 0xFFFF) continue;
        memset(&r, 0, 24); r.attr = 0xFF; fmt(r.name, "%c:", i + 'A'); fadd(w, &r);
    }
    f->sel = sel < f->n ? sel : f->n ? f->n - 1 : 0; w->dirty = 1;
    for (i = 0; was[0] && i < f->n; i++) { getrec(w, fidx(w, i), &r); if (!icmp(r.name, was)) f->sel = i; }   /* stay on the same file */
}
static void refreshfiles(void) { int i; for (i = 0; i < MAXW; i++) if (wins[i].used && wins[i].app == AP_FILES) filesload(&wins[i]); }
static int isprog(const char *n) { return isub(n, ".COM") || isub(n, ".EXE") || isub(n, ".BAT"); }
static void filesopen(struct win *w) {
    struct files *f = &w->u.f; struct frec r; char p[90], from[14]; int i, l;
    if (!f->n) return;
    getrec(w, fidx(w, f->sel), &r);
    if (r.attr == 0xFF) { fmt(f->path, "%c:\\", r.name[0]); f->sel = f->top = 0; filesload(w); return; }
    if (r.attr & 16) {
        from[0] = 0; l = slen(f->path);
        if (r.name[0] == '.') { for (i = l - 1; i > 0 && f->path[i - 1] != '\\'; i--); f->path[l - 1] = 0; scpy(from, f->path + i); f->path[i] = 0; }
        else if (l + slen(r.name) > 64) { alert("Files", "That folder is nested too deep for DOS."); return; }
        else { scat(f->path, r.name); scat(f->path, "\\"); }
        f->sel = f->top = 0; filesload(w);
        for (i = 0; from[0] && i < f->n; i++) { getrec(w, fidx(w, i), &r); if (!icmp(r.name, from)) f->sel = i; }
        return;
    }
    if (isprog(r.name)) { if (isub(r.name, "LANTERN.EXE")) { say("You're already in it."); return; } runprog(f->path, r.name); return; }
    fmt(p, "%s%s", f->path, r.name); openwith(p);
}
static int badname(const char *n) { int i, d = 0, b = 0; for (i = 0; n[i]; i++) { if (n[i] == '.') { if (d++ || !i) return 1; b = 0; } else if (n[i] <= ' ' || isub("\\/:*?\"<>|+,;=[]", (char[2]){ n[i], 0 }) || ++b > (d ? 3 : 8)) return 1; } return !i; }
static int copyfile(const char *a, const char *b) {
    int h = fopen_(a), g, n = -1, ok = 1; if (h < 0) return 0;
    if ((g = fcreate(b)) < 0) { fclose_(h); return 0; }
    while (ok && (n = fread_(h, tbuf, 512)) > 0) if (fwrite_(g, tbuf, n) != n) ok = 0;
    if (n < 0) ok = 0;
    fclose_(h); fclose_(g); if (!ok) fdelete(b);
    return ok;
}
static void filesbtn(struct win *w, int id) {
    struct files *f = &w->u.f; struct frec r; char a[90], b[90], in[70]; int i;
    memset(&r, 0, sizeof r); if (f->n) getrec(w, fidx(w, f->sel), &r);
    if (id == B_OPEN) { filesopen(w); return; }
    if (id == B_SORT) { opensort(f->path, 0); return; }
    if (id == B_AGAIN) { rescan(f->path); alldirty = 1; refreshfiles(); say("Looked again: %d here.", f->n); return; }
    if (id == B_NEW) {
        in[0] = 0; if (dialog("New folder", "Name, up to 8 letters:", "&Create|&Cancel", in, 12) || !in[0]) return;
        fmt(a, "%s%s", f->path, in); if (badname(in) || !fmkdir(a)) alert("New folder", "DOS can't make a folder with that name here."); refreshfiles(); return;
    }
    if (!r.name[0] || r.name[0] == '.' || r.attr == 0xFF) { say("Pick a file first."); return; }
    fmt(a, "%s%s", f->path, r.name);
    if (id == B_REN) {
        scpy(in, r.name); if (dialog("Rename", "New name (8 letters, a dot, 3 letters):", "&Rename|&Cancel", in, 12) || !in[0] || !icmp(in, r.name)) return;
        fmt(b, "%s%s", f->path, in); if (badname(in) || exists(b) || !frename(a, b)) alert("Rename", "That name is taken or isn't a valid DOS name."); refreshfiles();
    } else if (id == B_DEL) {
        fmt(dtext, "Delete %s for good?\nDOS has no recycle bin.", r.name); if (!confirm("Delete", "&Delete")) return;
        if (r.attr & 16 ? !frmdir(a) : !fdelete(a)) alert("Delete", r.attr & 16 ? "Only empty folders can be deleted." : "DOS wouldn't delete that file."); refreshfiles();
    } else if (id == B_COPY) {
        if (r.attr & 16) { say("Copy works on files, not folders."); return; }
        scpy(in, f->path); for (i = 0; i < MAXW; i++) if (&wins[i] != w && wins[i].used && wins[i].ws == ws && wins[i].app == AP_FILES) scpy(in, wins[i].u.f.path);
        fmt(dtext, "Copy %s to which folder?\n(A second Files window fills this in for you.)", r.name);
        if (dialog("Copy", dtext, "&Copy|Ca&ncel", in, 64) || !in[0]) return;
        if (in[slen(in) - 1] != '\\') scat(in, "\\");
        fmt(b, "%s%s", in, r.name); if (!icmp(a, b)) { say("It's already in that folder."); return; }
        if (exists(b)) { fmt(dtext, "%s is already there.\nReplace it?", r.name); if (!confirm("Copy", "&Replace")) return; }
        if (copyfile(a, b)) say("Copied %s to %s", r.name, in); else alert("Copy", "That didn't work. Check the folder and free space.");
        refreshfiles();
    }
}
static void filesdraw(struct win *w) {
    struct files *f = &w->u.f; struct frec r; int i, rows, y;
    btnstart(); btn(B_OPEN, "&Open"); btn(B_SORT, "&Sort"); btn(B_COPY, "&Copy"); btn(B_REN, "&Rename"); btn(B_NEW, "&New"); btn(B_DEL, "&Delete"); btn(B_AGAIN, "Re&fresh"); btnend();
    fill(0, w->btop, cw, ch, ' ', A(TEXT, PANEL)); rows = ch - w->btop; keepvis(f->sel, &f->top, rows);
    if (!f->n) str(1, w->btop + 1, "This folder is empty.", A(DIM, PANEL));
    for (i = 0; i < rows && f->top + i < f->n; i++) {
        int on = f->top + i == f->sel, bg = on ? (isfocused(w) && !w->zone ? ACC : ACCD) : PANEL, fg, d; y = w->btop + i;
        getrec(w, fidx(w, f->top + i), &r); d = r.attr == 0xFF || r.attr & 16; fg = on ? BG : d ? TEAL : isprog(r.name) ? GREEN : TEXT;
        if (on) fill(0, y, cw, 1, ' ', A(BG, bg));
        put(1, y, d ? 0xFE : ' ', A(fg, bg)); str(3, y, r.name[0] == '.' ? ".. (up)" : r.name, A(fg, bg)); if (!on) fg = DIM;
        if (r.attr == 0xFF) str(17, y, "drive", A(fg, bg)); else if (d) str(17, y, "folder", A(fg, bg)); else strf(15, y, A(fg, bg), "%8u", r.size);
        if (cw > 36 && r.date) strf(26, y, A(fg, bg), "%d-%02d-%02d", 1980 + (r.date >> 9), r.date >> 5 & 15, r.date & 31);
    }
}

/* ----------------------------------------------------------------- editor */
static u8 ech(u32 i) { return *(FS u8 *)i; }
static long nextrow(struct edit *e, u32 o, int wid) {                    /* where the next screen row starts, -1 at the end */
    int i; u32 sp = 0;
    for (i = 0; i < wid; i++, o++) { if (o >= e->len) return -1; if (ech(o) == '\n') return o + 1; if (ech(o) == ' ') sp = o + 1; }
    if (o >= e->len) return -1;
    if (ech(o) == '\n') return o + 1;
    if (ech(o) == ' ') return o + 1;
    return sp ? sp : o;
}
static u32 rowof(struct edit *e, u32 c, int wid) {
    u32 p = c; long n; while (p && ech(p - 1) != '\n') p--;
    while ((n = nextrow(e, p, wid)) >= 0 && n <= c) p = n;
    return p;
}
static int ewid(struct win *w) { return w->w - 3; }
static int erows(struct win *w) { return w->h - 2 - w->btop; }
static void edvis(struct win *w) {
    struct edit *e = &w->u.e; int wid = ewid(w), i, r = erows(w); long n = e->top; u32 c;
    setfs(w->seg); c = rowof(e, e->cur, wid);
    e->top = rowof(e, e->top, wid);
    if (c >= e->top) for (i = 0, n = e->top; i < r && n >= 0; i++) { if (n == c) return; n = nextrow(e, n, wid); }
    if (c >= e->top) for (i = 1; i < r && c; i++) c = rowof(e, c - 1, wid);
    e->top = c;
}
static void editdraw(struct win *w) {
    struct edit *e = &w->u.e; int y, wid = ewid(w), i; long o, n; u8 ln[102];
    btnstart(); if (!e->ro) { btn(B_SAVE, "Save  ^S"); btn(B_SAVEAS, "Save as"); } btn(B_BACK, "Close"); btnend();
    fill(0, w->btop, cw, ch, ' ', A(TEXT, PANEL)); edvis(w); setfs(w->seg); o = e->top;
    for (y = w->btop; y < ch && o >= 0; y++) {
        n = nextrow(e, o, wid); i = (n < 0 ? e->len : n) - o; if (i > 101) i = 101;
        fget(ln, o, i); if (i && ln[i - 1] == '\n') i--;
        ln[i] = 0;
        { int k; for (k = 0; k < i && k < wid; k++) put(1 + k, y, ln[k] < 32 ? ' ' : ln[k], A(TEXT, PANEL)); }
        if (e->cur >= o && (n < 0 || e->cur < n) && isfocused(w) && !w->zone) { int k = e->cur - o; put(1 + k, y, k < i ? ln[k] : ' ', A(BG, ACC)); }
        o = n;
    }
}
static u16 ecap(struct win *w) { return w->seg2; }                       /* seg2 holds the size of the text block */
static void edins(struct win *w, int c) {
    struct edit *e = &w->u.e; if (e->ro) { say("This file is open for reading only."); return; }
    if (e->len + 1 >= ecap(w)) { say("This page is full."); return; }
    setfs(w->seg); fmove(e->cur + 1, e->cur, e->len - e->cur); *(FS u8 *)(u32)e->cur = c; e->cur++; e->len++; e->dirty = 1;
}
static int edsave(struct win *w, int as) {
    struct edit *e = &w->u.e; char in[84]; int h, n = 0, c, ok = 1; u32 i;
    if (e->ro) return 1;
    if (as || !e->path[0]) {
        scpy(in, e->path[0] ? e->path : startdir); if (!e->path[0]) scat(in, "NOTE.TXT");
        if (dialog("Save as", "Save this page as:", "&Save|&Cancel", in, 78) || !in[0]) return 0;
        if (icmp(in, e->path) && exists(in)) { fmt(dtext, "%s\nalready exists. Replace it?", in); if (!confirm("Save as", "&Replace")) return 0; }
    } else scpy(in, e->path);
    if ((h = fcreate(in)) < 0) { alert("Save", "DOS can't write a file by that name there."); return 0; }
    for (i = 0; i < e->len; i++) {
        setfs(w->seg); c = ech(i); if (c == '\n') tbuf[n++] = 13;
        tbuf[n++] = c; if (n > 508) { ok &= fwrite_(h, tbuf, n) == n; n = 0; }
    }
    ok &= fwrite_(h, tbuf, n) == n; fclose_(h);
    if (!ok) { alert("Save", "The disk filled up before the page was saved.\nTry another drive."); return 0; }
    scpy(e->path, in); e->dirty = 0; refreshfiles(); say("Saved %s", in); return 1;
}
static int editkey(struct win *w, int k) {
    struct edit *e = &w->u.e; int wid = ewid(w), i, col; u32 r; long n;
    setfs(w->seg); w->dirty = 1; r = rowof(e, e->cur, wid); col = e->cur - r;
    switch (k) {
        case K_LT: if (e->cur) e->cur--; break;
        case K_RT: if (e->cur < e->len) e->cur++; break;
        case K_UP: case K_PGUP: case K_DN: case K_PGDN:
            for (i = k == K_UP || k == K_DN ? 1 : erows(w) - 1; i > 0; i--) {
                if (k == K_UP || k == K_PGUP) { if (!r) { if (k == K_UP) return 0; break; } r = rowof(e, r - 1, wid); }
                else { n = nextrow(e, r, wid); if (n < 0) break; r = n; }
            }
            if (e->want > col) col = e->want;
            n = nextrow(e, r, wid); i = (n < 0 ? e->len + 1 : n) - r - 1; e->want = col; e->cur = r + (col < i ? col : i); return 1;
        case K_HOME: e->cur = r; break;
        case K_END: n = nextrow(e, r, wid); e->cur = n < 0 ? e->len : n - 1; break;
        case K_BS: if (!e->cur || e->ro) break; e->cur--; /* fall through */
        case K_DEL: if (e->cur >= e->len || e->ro) break; fmove(e->cur, e->cur + 1, e->len - e->cur - 1); e->len--; e->dirty = 1; break;
        case K_ENTER: edins(w, '\n'); break;
        case 19: edsave(w, 0); break;
        default: if (k < 32 || k > 255) { return 0; } edins(w, k);
    }
    e->want = 0; return 1;
}
static struct win *editin(struct win *w, const char *path) {      /* fill a fresh editor window */
    struct edit *e; u32 cap = 16000, sz = 0; int h, got, i, n; 
    if (path && exists(path)) { sz = *(u32 *)(dta + 26); if (sz + 6000 > cap) cap = sz + 6000; if (cap > 60000) cap = 60000; }
    e = &w->u.e; w->seg = dalloc(cap / 16 + 1); w->seg2 = cap;
    if (!w->seg) { detach(w); alert("Editor", "Not enough memory. Close a window first."); return 0; }
    if (path) {
        if (path != e->path) scpy(e->path, path);
        if ((h = fopen_(path)) >= 0) {
            while ((got = fread_(h, tbuf, 512)) > 0) {
                for (i = n = 0; i < got; i++) { if (!tbuf[i]) e->ro = 1; if (tbuf[i] != 13 && tbuf[i] != 26) tbuf[n++] = tbuf[i]; }
                if (e->len + n + 2 > cap) { e->ro = 1; break; }
                setfs(w->seg); fput(e->len, tbuf, n); e->len += n;
            }
            fclose_(h);
        }
        if (e->ro) say("Open for reading only: it's too long or isn't plain text.");
    }
    return w;
}

static struct win *openedit(const char *path) { struct win *w = attach(AP_EDIT); return w ? editin(w, path) : 0; }

/* ------------------------------------------------------------------ clock */
static int dow(int y, int m, int d) { static const u8 t[] = { 0,3,2,5,0,3,5,1,4,6,2,4 }; if (m < 3) y--; return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7; }
static void clockdraw(struct win *w) {
    int h, m, s, y, mo, d, i, x, r, first, len; char b[40];
    gettime(); h = hour12(); m = now.m; s = now.s; y = now.y; mo = now.mo; d = now.d;
    fill(0, 0, cw, ch, ' ', A(TEXT, PANEL));
    r = ch >= 15 ? (ch - 15) / 2 + 1 : ch >= 6 ? (ch - 6) / 2 : 0;
    if (cw >= 36) { fmt(b, s & 1 ? "%2d %02d" : "%2d:%02d", h, m); x = (cw - 39) / 2; bigtext(x, r, b, ACC, ACCD, PANEL, 8); r += 5; hbar((cw - 30) / 2, r - 1, 30, s + 1, 60, ACCD, PANEL); str((cw - 30) / 2 + 31, r - 1, ampm(), A(ACC, PANEL)); }
    else { fmt(b, "%2d:%02d:%02d %s", h, m, s, ampm()); str((cw - 11) / 2, r, b, A(ACC, PANEL)); r += 2; }
    fmt(b, "%s %d, %d", mon[mo - 1], d, y); str((cw - slen(b)) / 2, r, b, A(BRIGHT, PANEL)); r += 2;
    if (ch - r < 7 || cw < 21) return;
    x = (cw - 20) / 2; str(x, r++, "Mo Tu We Th Fr Sa Su", A(DIM, PANEL)); first = (dow(y, mo, 1) + 6) % 7;
    len = mo == 2 ? 28 + (!(y % 4) && (y % 100 || !(y % 400))) : 30 + ((mo + (mo > 7)) & 1);
    for (i = 1; i <= len; i++) { int c = (first + i - 1) % 7, q = (first + i - 1) / 7; strf(x + c * 3, r + q, i == d ? A(BG, ACC) : c > 4 ? A(TEAL, PANEL) : A(TEXT, PANEL), "%2d", i); }
}

/* --------------------------------------------------------------- fireflies
   Each one has its own rhythm.  Seeing a neighbor flash nudges it forward a
   little (Mirollo and Strogatz, 1990), and order appears with no conductor. */
static void flyinit(struct win *w) { struct flies *f = &w->u.fl; int i; f->n = 24; f->t = 0; for (i = 0; i < 24; i++) { f->x[i] = rnd(1000); f->y[i] = rnd(1000); f->vx[i] = rnd(5) - 2; f->vy[i] = rnd(5) - 2; f->ph[i] = rnd(250); f->gl[i] = 0; } }
static void flytick(struct win *w) {
    struct flies *f = &w->u.fl; int i, j, best = 0; u8 hist[8]; u8 fl[24];
    if (frameno & 1) return;
    f->t++; w->dirty = !(f->t & 1); memset(hist, 0, 8); memset(fl, 0, 24);
    for (i = 0; i < f->n; i++) {
        int x = f->x[i] + f->vx[i], y = f->y[i] + f->vy[i];
        if (x < 0 || x > 999) f->vx[i] = -f->vx[i], x = f->x[i];
        if (y < 0 || y > 999) f->vy[i] = -f->vy[i], y = f->y[i];
        if (!rnd(90)) f->vx[i] = rnd(7) - 3, f->vy[i] = rnd(5) - 2;
        f->x[i] = x; f->y[i] = y; if (f->gl[i]) f->gl[i]--;
        if (f->ph[i] >= 252) fl[i] = 1; else f->ph[i] += 3;
    }
    for (i = 0; i < f->n; i++) if (fl[i]) { f->ph[i] = 0; f->gl[i] = 14; for (j = 0; j < f->n; j++) if (!fl[j] && f->ph[j] > 20) {
        int dx = f->x[i] - f->x[j], dy = f->y[i] - f->y[j]; if (dx * dx + dy * dy < 160000L) { int p = f->ph[j] + f->ph[j] / 24 + 1; f->ph[j] = p > 252 ? 252 : p; } } }
    for (i = 0; i < f->n; i++) hist[f->ph[i] >> 5]++;
    for (i = 0; i < 8; i++) if (hist[i] + hist[(i + 1) & 7] > best) best = hist[i] + hist[(i + 1) & 7];
    f->sync = best * 100 / f->n;
}
static void flydraw(struct win *w) {
    struct flies *f = &w->u.fl; int i, h;
    btnstart(); btn(B_SHAKE, "&Shake the jar"); btnend(); h = ch - w->btop - 1; if (h < 1) h = 1;
    fill(0, w->btop, cw, ch, ' ', A(TEXT, BG));
    for (i = 0; i < f->n; i++) { int g = f->gl[i]; put(f->x[i] * cw / 1000, w->btop + f->y[i] * h / 1000, g > 9 ? 0x0F : g > 3 ? 0x07 + 0xF2 : 0xFA, A(g > 9 ? BRIGHT : g > 5 ? ACC : g ? ACCD : LINE, BG)); }
    fill(0, ch - 1, cw, 1, ' ', A(DIM, PANEL)); i = strf(0, ch - 1, A(f->sync > 90 ? ACC : DIM, PANEL), "In step %3d%% ", f->sync); if (cw - i > 4) hbar(i, ch - 1, cw - i, f->sync, 100, f->sync > 90 ? ACC : TEALD, PANEL);
}

/* ------------------------------------------------------------------ snake */
static void snakefood(struct snake *s) { int i; do { s->fx = rnd(s->w); s->fy = rnd(s->h); for (i = 0; i < s->len && (s->x[i] != s->fx || s->y[i] != s->fy); i++); } while (i < s->len); }
static void snakenew(struct win *w) {
    struct snake *s = &w->u.sn; int i; s->w = w->w - 2; s->h = (w->h - 3) * 2; s->len = 5; s->dir = s->ndir = 1; s->dead = 2; s->t = 0;
    for (i = 0; i < 5; i++) s->x[i] = s->w / 2 - i, s->y[i] = s->h / 2;
    snakefood(s); w->dirty = 1;
}
static void snaketick(struct win *w) {
    struct snake *s = &w->u.sn; int i, x, y;
    if (s->w != w->w - 2 || s->h != (w->h - 3) * 2) { snakenew(w); return; }
    if (s->dead || !isfocused(w) || mode || ++s->t < (s->len > 40 ? 4 : 7 - s->len / 14)) return;
    s->t = 0; s->dir = s->ndir; x = s->x[0] + (s->dir == 1) - (s->dir == 0); y = s->y[0] + (s->dir == 3) - (s->dir == 2); w->dirty = 1;
    for (i = 0; i < s->len - 1; i++) if (s->x[i] == x && s->y[i] == y) break;
    if (x < 0 || y < 0 || x >= s->w || y >= s->h || i < s->len - 1) { s->dead = 1; snd(140, 14); return; }
    if (x == s->fx && y == s->fy) { if (s->len < 249) s->len++; snd(440, 4); i = 1; if (s->len - 5 > cfg.best[0]) cfg.best[0] = s->len - 5; } else i = 0;
    { int k; for (k = s->len - 1; k > 0; k--) s->x[k] = s->x[k - 1], s->y[k] = s->y[k - 1]; }
    s->x[0] = x; s->y[0] = y; if (i) snakefood(s);
}
static void dot(int x, int y, int c) {            /* half-height pixels: square, and twice the rows */
    GS u16 *p; int top, bot; u16 v; if (x >= cw || y / 2 >= ch - 1) return;
    p = &BB[(cy + y / 2) * SW + cx + x]; v = *p; top = v >> 8 & 15; bot = v >> 12; if (y & 1) bot = c; else top = c; *p = 0xDF | A(top, bot) << 8;
}
static void snakedraw(struct win *w) {
    struct snake *s = &w->u.sn; int i; const char *m = s->dead == 2 ? " Arrow keys to start " : " Ouch! Enter to try again ";
    w->nb = 0; w->zone = 0; w->btop = 0; fill(0, 0, cw, ch - 1, 0xDF, A(BG, BG)); dot(s->fx, s->fy, RED);
    for (i = s->len - 1; i >= 0; i--) dot(s->x[i], s->y[i], i ? (i & 1 ? GREEN : TEAL) : ACC);
    fill(0, ch - 1, cw, 1, ' ', A(DIM, PANEL)); strf(1, ch - 1, A(DIM, PANEL), "Eaten %d   Best %d", s->len - 5, cfg.best[0]);
    if (s->dead) str((cw - slen(m)) / 2, ch / 2 - 2, m, A(BG, ACC));
}

/* ----------------------------------------------------------------- bricks
   A firefly, a paddle and a wall.  Everything is kept in proportion, so the
   window can be resized in the middle of a game. */
enum { BR_READY, BR_PLAY, BR_OVER };
static const u16 wall[6][6] = {                       /* ten bits a row */
 { 0x000, 0x3FF, 0x3FF, 0x3FF, 0x3FF, 0x000 },         /* a plain wall to start */
 { 0x155, 0x2AA, 0x155, 0x2AA, 0x155, 0x2AA },         /* checkers  */
 { 0x030, 0x0FC, 0x1B6, 0x1B6, 0x0FC, 0x030 },         /* a lantern */
 { 0x030, 0x078, 0x0FC, 0x1FE, 0x3FF, 0x3FF },         /* a pyramid */
 { 0x0CC, 0x078, 0x1B6, 0x3FF, 0x2FD, 0x0CC },         /* a visitor */
 { 0x1CE, 0x3FF, 0x3FF, 0x1FE, 0x0FC, 0x030 } };       /* a heart   */
static int padw(struct bricks *s) { int p = s->wide ? s->w / 4 : s->w / 6; return p < 5 ? 5 : p; }
static void brserve(struct bricks *s) { int i; for (i = 0; i < 4; i++) s->b[i].on = 0; for (i = 0; i < 3; i++) s->gift[i].kind = 0; s->b[0].on = 1; s->b[0].x = s->pad; s->b[0].y = (s->h - 3) * 64 + 32; s->state = BR_READY; s->slow = s->wide = s->combo = 0; }
static void brlevel(struct bricks *s) {
    int r, c; const u16 *p = wall[s->level % 6]; s->left = 0;
    for (r = 0; r < 6; r++) for (c = 0; c < 10; c++) {
        s->g[r][c] = 0; if (!(p[r] >> (9 - c) & 1)) continue;
        s->g[r][c] = !rnd(7) ? 3 : rnd(12) < s->level ? 2 : 1; s->left++;      /* 1 plain, 2 takes two hits, 3 holds a gift */
    }
    brserve(s);
}
static void brnew(struct win *w) { struct bricks *s = &w->u.br; s->w = w->w - 2; s->h = (w->h - 3) * 2; s->score = 0; s->lives = 3; s->level = 0; s->pad = s->w * 32; brlevel(s); w->dirty = 1; }
static int brvy(struct bricks *s) { int v = s->h * 64 / 72; v += v * (s->level > 10 ? 10 : s->level) / 16; if (s->slow) v = v * 2 / 3; return v < 12 ? 12 : v > 63 ? 63 : v; }
static int brhit(struct win *w, int x, int y) {        /* did the ball touch a brick at pixel x,y? */
    struct bricks *s = &w->u.br; int bw = s->w / 10, ox = (s->w - bw * 10) / 2, r = y / 2 - 1, c, i; u8 *g;
    if (x < ox || x >= ox + bw * 10 || r < 0 || r > 5) return 0;
    c = (x - ox) / bw; g = &s->g[r][c]; if (!*g) return 0;
    if (*g == 2) { *g = 1; note(1, 11); return 1; }
    if (*g == 3) for (i = 0; i < 3; i++) if (!s->gift[i].kind) { s->gift[i].kind = !rnd(8) ? 4 : 1 + rnd(3); s->gift[i].x = ox + c * bw + bw / 2; s->gift[i].y = y * 64; break; }
    *g = 0; s->left--; if (s->combo < 9) s->combo++;
    s->score += 10 * (6 - r) / 2 + s->combo; note(s->combo + 1, 11);
    return 1;
}
static void brgo(struct win *w);
static u16 brt;
static void brstep(struct win *w) {
    struct bricks *s = &w->u.br; int i, j, n, x, y, p, k; static u8 lastmx; struct ball *b;
    if (s->w != w->w - 2 || s->h != (w->h - 3) * 2) {   /* the window changed shape: stretch the game with it */
        int nw = w->w - 2, nh = (w->h - 3) * 2;
        for (i = 0; i < 4; i++) { s->b[i].x = (long)s->b[i].x * nw / s->w; s->b[i].y = (long)s->b[i].y * nh / s->h; s->b[i].vx = (long)s->b[i].vx * nw / s->w; }
        for (i = 0; i < 3; i++) s->gift[i].x = s->gift[i].x * nw / s->w, s->gift[i].y = (long)s->gift[i].y * nh / s->h;
        s->pad = (long)s->pad * nw / s->w; s->w = nw; s->h = nh; w->dirty = 1;
    }
    if (!isfocused(w) || mode || s->state == BR_OVER) return;
    p = padw(s) * 32; i = s->pad; k = held(); if (shifted() || peekb(0x40, 0x17) & 8) k = 0;
    s->pad += k * (s->w * 64 / 65);
    if (mx != lastmx) { lastmx = mx; if (mshow && mx > w->x && mx < w->x + w->w - 1) s->pad = (mx - w->x - 1) * 64 + 32; }
#ifdef BOT
    { int by = -1; if (SKIP && brt % 256 == 0) s->left = 0; for (i = 0; i < 4; i++) if (s->b[i].on && s->b[i].vy > 0 && s->b[i].y > by) by = s->b[i].y, s->pad = s->b[i].x + rnd(200) - 100; if (s->state == BR_READY) brgo(w); i = s->pad; }
#endif
    if (s->pad < p) s->pad = p;
    if (s->pad > s->w * 64 - p) s->pad = s->w * 64 - p;
    if (s->pad != i) w->dirty = 1;
    if (s->state == BR_READY) { s->b[0].x = s->pad; s->b[0].y = (s->h - 3) * 64 + 32; return; }
    if (!(brt & 3)) { if (s->slow) s->slow--; if (s->wide) s->wide--; }
    w->dirty = 1; k = brvy(s);
    for (i = n = 0; i < 4; i++) {
        b = &s->b[i]; if (!b->on) continue;
        if (!(brt & 3)) b->tx = b->x >> 6, b->ty = b->y >> 6;
        b->vy = b->vy < 0 ? -k : k;
        x = b->x + b->vx; if (x < 0 || x >= s->w * 64 || brhit(w, x >> 6, b->y >> 6)) b->vx = -b->vx; else b->x = x;
        y = b->y + b->vy; if (y < 0 || brhit(w, b->x >> 6, y >> 6)) b->vy = -b->vy;
        else {
            b->y = y;
            if (b->vy > 0 && y >> 6 >= s->h - 2 && y >> 6 < s->h && b->x > s->pad - p - 48 && b->x < s->pad + p + 48) {
                b->vy = -k; b->y = (s->h - 3) * 64 + 32; s->combo = 0;
                b->vx = (long)(b->x - s->pad) * k * 5 / (p * 4) + (int)rnd(5) - 2;        /* where it lands decides where it goes */
            } else if (y >> 6 >= s->h) { b->on = 0; continue; }
        }
        n++;
    }
    for (i = 0; i < 3; i++) if (s->gift[i].kind) {
        s->gift[i].y += s->h * 64 / 200 + 4; y = s->gift[i].y >> 6;
        if (y >= s->h - 2 && s->gift[i].x * 64 > s->pad - p - 64 && s->gift[i].x * 64 < s->pad + p + 64) {
            k = s->gift[i].kind; s->gift[i].kind = 0; s->score += 25; snd(392, 1);
            if (k == 1) s->wide = 220; else if (k == 2) s->slow = 160; else if (k == 4) { if (s->lives < 9) s->lives++; }
            else for (j = 0; j < 4 && n; j++) if (!s->b[j].on) {        /* one firefly becomes several */
                for (x = 0; !s->b[x].on; x++); s->b[j] = s->b[x]; s->b[j].vx = (j & 1 ? 1 : -1) * (12 + 9 * j); n++; }
        } else if (y >= s->h) s->gift[i].kind = 0;
    }
    if (s->score > cfg.best[1]) cfg.best[1] = s->score;
    if (!s->left) { snd(523, 1); s->level++; brlevel(s); return; }
    if (!n) { snd(147, 1); if (--s->lives) brserve(s); else s->state = BR_OVER; }
}
static void brtick(struct win *w) {
    static u16 acc; int l = w->u.br.lives; acc += pace; if (acc > 1536) acc = 1536;
    while (acc >= 256) { acc -= 256; brt++; brstep(w); if (w->u.br.lives != l) { acc = 0; break; } }
}
static void brgo(struct win *w) {
    struct bricks *s = &w->u.br; w->dirty = 1;
    if (s->state == BR_OVER) brnew(w);
    else if (s->state == BR_READY) { s->state = BR_PLAY; s->b[0].vy = -1; s->b[0].vx = (rnd(2) ? 1 : -1) * (8 + rnd(12)); s->b[0].tx = s->b[0].x >> 6; s->b[0].ty = s->b[0].y >> 6; }
}
static void brdraw(struct win *w) {
    static const u8 col[6] = { RED, PINK, ACC, GREEN, TEAL, BLUE }; static const char gl[] = " WSM+";
    struct bricks *s = &w->u.br; int i, j, r, c, bw = s->w / 10, ox = (s->w - bw * 10) / 2, p = padw(s), x; const char *m;
    w->nb = 0; w->zone = 0; w->btop = 0; fill(0, 0, cw, ch - 1, ' ', A(BG, BG));
    for (r = 0; r < 6; r++) for (c = 0; c < 10; c++) if ((j = s->g[r][c])) {
        for (i = 0; i < bw - 1; i++) put(ox + c * bw + i, r + 1, j == 2 ? 0xB2 : 0xD6, A(j == 2 ? BRIGHT : col[r], BG));
        if (j == 3) put(ox + c * bw + (bw - 1) / 2, r + 1, 0x0F, A(BRIGHT, col[r]));
    }
    for (i = 0; i < 4; i++) if (s->b[i].on) { if (s->state == BR_PLAY) dot(s->b[i].tx, s->b[i].ty, ACCD); dot(s->b[i].x >> 6, s->b[i].y >> 6, BRIGHT); }
    x = (s->pad >> 6) - p / 2; for (i = 0; i < p; i++) put(x + i, ch - 2, 0xDF, A(s->wide ? GREEN : ACC, BG));
    for (i = 0; i < 3; i++) if (s->gift[i].kind) put(s->gift[i].x, s->gift[i].y >> 7, gl[s->gift[i].kind], A(BG, GREEN));
    fill(0, ch - 1, cw, 1, ' ', A(DIM, PANEL)); x = strf(1, ch - 1, A(ACC, PANEL), "%d", s->score);
    x = strf(x, ch - 1, A(DIM, PANEL), "  Level %d  Lives %d  Best %d", s->level + 1, s->lives, cfg.best[1]);
    if (s->state == BR_PLAY) return;
    if (s->state == BR_OVER) m = " Lights out! Enter to play again "; else m = " Space to let the firefly go ";
    str((cw - slen(m)) / 2, ch / 2 + 2, m, A(BG, ACC));
    if (s->state == BR_READY && !s->level && s->lives == 3 && ch > 15) { m = "Arrow keys or mouse. Catch what falls:"; str((cw - slen(m)) / 2, ch / 2 + 4, m, A(TEXT, BG)); m = "W wide  S slow  M more  + extra life"; str((cw - slen(m)) / 2, ch / 2 + 5, m, A(GREEN, BG)); }
}

/* ---------------------------------------------------------------- welcome */
static const char *const helptext[] = {
 "#Welcome to LANTERN", "",
 "A keyboard desktop for DOS. Windows never overlap: each new one splits the space, so you can see everything at once.", "",
 "#Start here",
 "Press *P for Sample papers, then Sort them, then Piles. It reads every page and works out which ones belong together.",
 "Press *R to watch four sorting methods race.", "",
 "#In a window",
 "*Arrows|move through a list", "*Enter|open or press", "*Tab|jump to the text buttons", "*A letter|press the button with that letter lit", "*Esc|open the menu", "",
 "#Between windows",
 "*F6|next window", "*Alt+Arrows|go to the window that way", "*Alt+Shift+Arrows|swap places with it", "*F2 / Alt+D|open a program", "*F3 / Alt+F|full screen and back", "*F4 / Alt+Q|close", "*F5 / Alt+R|resize, using arrows", "*F7 / Alt+M|move, using arrows", "*Alt+S|flip side by side and stacked", "*Alt+H, Alt+V|next one opens beside, or below", "",
 "#Desktops",
 "*Alt+1 to 5|go to that desktop", "*Alt+Shift+1 to 5|send the window there", "",
 "Lantern remembers your windows and where you put them. F10 has Reset desktop to start fresh.", "",
 "#Writing",
 "Opening a text file asks which editor to use. *Editor is small and simple. *Nightjar is the bigger one: menus, undo, select, copy and paste, find and replace.", "",
 "*Shift+Arrows|select, or drag the mouse", "*Ctrl+Z, Ctrl+Y|undo, redo", "*Ctrl+X, C, V|cut, copy, paste", "*Ctrl+F, Ctrl+G|find, find the next one", "*Ctrl+R|replace", "*Ctrl+S|save", "*Tab|Nightjar's menus list the rest", "",
 "#DOS commands",
 "F2 has a DOS prompt that runs inside Lantern. Programs that need the whole screen take it, then bring you back.", "",
 "*Up, Down|earlier commands", "*Tab|fill in a file name", "*PgUp, PgDn|scroll", "*NIGHTJAR file|open it in Nightjar", "*COMMAND|a full-screen DOS prompt", "*EXIT|close the prompt", "",
 "#Mouse",
 "Click anything: buttons, desktops, the bottom row. Drag the line between two windows to resize. Double-click opens a file.", "",
 "#A file is missing?",
 "DOSBox may not notice files you add from Windows. Press *F for Refresh in the Files window.", "",
 "#Games",
 "Press F2 and pick Games for Snake and Bricks. They pause when you switch to another window.", "",
 "#Look",
 "*F8|next color theme", "*F9|screen size: 100 wide fills a widescreen window", "",
 "#Under the hood",
 "Everything on screen comes from one small file with no libraries. The sorters run side by side by swapping stacks. Piles use word counts, rare words weigh more, and the most alike join first: the way libraries tried it from the 1950s to the 1970s.", "",
 "Files are only ever moved when you say so, and Undo puts them back.", 0 };
static int helprows;
static void helpdraw(struct win *w) {
    struct help *h = &w->u.h; int y, i, x; const char *s, *q; btnstart(); btn(B_OPEN, "Sample &papers"); btn(B_RACE, "&Race"); btnend();
    fill(0, w->btop, cw, ch, ' ', A(TEXT, PANEL)); y = -(int)h->top; clip(cx, cy + w->btop, cw, ch - w->btop);
    for (i = 0; (s = helptext[i]); i++) {
        if (*s == '#') { if (y >= 0) str(1, y, s + 1, A(ACC, PANEL)); y++; continue; }
        if (*s == '*') { for (q = s + 1, x = 1; *q != '|'; q++, x++) if (y >= 0) put(x, y, *q, A(BRIGHT, PANEL)); q++; x = cw > 48 ? 20 : x + 2;
            if (x + slen(q) > cw) { y++; x = 3; } if (y >= 0) str(x, y, q, A(TEXT, PANEL)); y++; continue; }
        for (x = 1; *s; ) {                         /* word wrap */
            int l = 0, hot = *s == '*'; s += hot; while (s[l] && s[l] != ' ') l++;
            if (x + l > cw - 1) { x = 1; y++; }
            while (l--) { if (y >= 0) put(x, y, *s, A(hot ? BRIGHT : TEXT, PANEL)); x++; s++; }
            if (*s == ' ') s++, x++;
        }
        y++;
    }
    helprows = y + h->top; w->u.h.top = h->top; 
}
