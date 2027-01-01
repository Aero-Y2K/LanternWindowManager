/* ============================================================================
   NIGHTJAR  -  Lantern's bigger text editor

   Named after the bird that comes out at dusk.  Pull-down menus, undo and redo,
   selecting, cut/copy/paste (shared with Windows in DOSBox-X), find and
   replace, word wrap, line numbers and a status line.

   Each window owns two far blocks: seg holds the page, one byte a letter with
   a bare \n between lines, and seg2 holds the undo history.
   ========================================================================= */
#define NIGHT
#include "base.h"
#include "share.h"

#define NONE 0xFFFF
#define FULL 60000u                      /* the longest page, in letters */
#ifndef HIST
#define HIST 60000u                      /* and the longest history */
#endif
static struct win *W; static struct edit *e;
static int wid, rows, numw;              /* text columns, text rows, room for line numbers */
static u8 buf[512];

/* From here on everything is about window w.  Must be called again after
   anything that lets the desktop run, since it may draw other windows. */
static void begin(struct win *w) {
    W = w; if (!w) return;
    e = &w->u.e; setfs(w->seg); numw = cfg.view & 2 && w->w >= 34 ? 6 : 0; wid = w->w - 4 - numw; rows = w->h - 3 - w->btop; if (rows < 1) rows = 1;
}
static int ask(const char *t, const char *s, const char *b, char *in, int max) { struct win *w = W; int r = xdialog(t, s, b, in, max); begin(w); return r; }
static void tell(const char *t, const char *s) { ask(t, s, "&OK", 0, 0); }

static u8 at(u32 i) { return *(FS u8 *)i; }
static void fcopy(u16 ds, u16 d, u16 ss, u16 s, u32 n) {        /* between two far blocks */
    u32 di = d, si = s;
    asm volatile("pushw %%ds\n pushw %%es\n movw %w3,%%es\n movw %w4,%%ds\n addr32 rep movsb\n popw %%es\n popw %%ds"
        : "+c"(n), "+D"(di), "+S"(si) : "d"((u32)ds), "a"((u32)ss) : "memory");
}

/* ---- rows and columns ---- */
static int step(int c, u8 k) { return k == 9 ? (c | 7) + 1 : c + 1; }
static long nextrow(u32 o) {                                     /* where the next screen row starts, -1 at the end */
    int c = 0; u32 sp = 0; u8 k;
    if (cfg.view & 1) { while (o < e->len) if (at(o++) == '\n') return o; return -1; }
    for (;;) {
        if (o >= e->len) return -1;
        k = at(o); if (k == '\n') return o + 1;
        if (c >= wid) return k == ' ' ? o + 1 : sp ? sp : o;
        c = step(c, k); o++; if (k == ' ' || k == 9) sp = o;
    }
}
static u32 rowof(u32 c) { u32 p = c; long n; while (p && at(p - 1) != '\n') p--; if (!(cfg.view & 1)) while ((n = nextrow(p)) >= 0 && n <= c) p = n; return p; }
static int colof(u32 r, u32 o) { int c = 0; while (r < o) c = step(c, at(r++)); return c; }
static u32 rowend(u32 r) { long n = nextrow(r); return n < 0 ? e->len : n - 1; }
static u32 offat(u32 r, int col) { int c = 0; u32 z = rowend(r); while (r < z && (c = step(c, at(r))) <= col) r++; return r; }
static void show(void) {                                         /* scroll so the cursor can be seen */
    u32 c = rowof(e->cur); long n; int i, k;
    W->dirty = 1; e->top = rowof(e->top > e->len ? e->len : e->top);
    if (cfg.view & 1) { k = colof(c, e->cur); if (k < e->left) e->left = k > 8 ? k - 8 : 0; if (k >= e->left + wid) e->left = k - wid + 9 > 0 ? k - wid + 9 : 0; } else e->left = 0;
    if (c >= e->top) for (i = 0, n = e->top; i < rows && n >= 0; i++) { if (n == c) return; n = nextrow(n); }
    if (c >= e->top) for (i = 1; i < rows && c; i++) c = rowof(c - 1);
    e->top = c;
}
/* line numbers: remember one place and count from there */
static u16 lineat(u32 o) {
    while (e->lnoff < o) if (at(e->lnoff++) == '\n') e->lnnum++;
    while (e->lnoff > o) if (at(--e->lnoff) == '\n') e->lnnum--;
    return e->lnnum + 1;
}

/* ---- changing the page ----
   Every change is written down first: what kind, where, and the letters.
   Undo walks the records backwards, redo walks them forwards. */
struct rec { u8 t; u16 pos, n; } __attribute__((packed));        /* t: 1 put in, 2 taken out, +4 belongs with the one before */
static u16 total(u16 off) { u16 v; setfs(W->seg2); v = *(FS u16 *)(u32)off; setfs(W->seg); return v; }
static void getr(u16 off, struct rec *r) { setfs(W->seg2); fget(r, off, 5); setfs(W->seg); }
static u16 grow(u16 seg, u16 used, u16 cap) {                    /* a bigger block with the same contents, or 0 */
    u16 s = dalloc(cap / 16 + 1); if (s) { fcopy(s, 0, seg, 0, used); dfree(seg); } return s;
}
static int room(u16 n) {
    u32 want = (u32)e->len + n + 8000; u16 s;
    if ((u32)e->len + n > FULL) { xsay("That won't fit. A page holds 60,000 letters."); return 0; }
    if ((u32)e->len + n + 2 <= e->cap) return 1;
    if (want > FULL + 2) want = FULL + 2;
    if (!(s = grow(W->seg, e->len, want))) { xsay("Not enough memory for that. Close a window first."); return 0; }
    W->seg = s; e->cap = want; setfs(s); return 1;
}
static void putin(u16 pos, u16 sseg, u16 soff, u16 n) {
    if (e->lnoff > pos) lineat(pos);
    fmove((u32)pos + n, pos, e->len - pos); fcopy(W->seg, pos, sseg, soff, n); e->len += n;
}
static void takeout(u16 pos, u16 n) {
    if (e->lnoff > pos) lineat(pos);
    fmove(pos, (u32)pos + n, e->len - pos - n); e->len -= n;
}
static int histroom(u32 need) {                                  /* make space for another record */
    struct rec r; u16 s, t; e->uend = e->upos; if (e->usave != NONE && e->usave > e->upos) e->usave = NONE;
    if (need > HIST) return 0;
    if (e->upos + need > e->ucap && e->ucap < HIST) {
        u32 want = e->upos + need + 8000; if (want > HIST) want = HIST;
        if ((s = grow(W->seg2, e->uend, want))) W->seg2 = s, e->ucap = want;
        setfs(W->seg);
    }
    if (need > e->ucap) return 0;
    while (e->upos + need > e->ucap) {                           /* forget the oldest step, whole */
        t = 0; do { getr(t, &r); t += r.n + 7; if (t < e->upos) getr(t, &r); } while (t < e->upos && r.t & 4);
        setfs(W->seg2); fmove(0, t, e->upos - t); setfs(W->seg);
        e->upos -= t; e->uend = e->upos; if (e->usave != NONE) e->usave = e->usave < t ? NONE : e->usave - t;
    }
    return 1;
}
static void record(int t, u16 pos, u16 sseg, u16 soff, u16 n) {
    struct rec r; u16 tot = n + 7; r.t = t; r.pos = pos; r.n = n;
    setfs(W->seg2); fput(e->upos, &r, 5); fcopy(W->seg2, e->upos + 5, sseg, soff, n); fput((u32)e->upos + 5 + n, &tot, 2); setfs(W->seg);
    e->upos += tot; e->uend = e->upos;
}
static void touched(void) { e->dirty = e->upos != e->usave; e->stale = 1; e->wpos = 0; e->want = 0; W->dirty = 1; }
/* the one way the page is edited: take dn letters out at pos, put n in */
static int change(u16 pos, u16 dn, u16 sseg, u16 soff, u16 n) {
    int keep; if (e->ro) { xsay("This page is open for reading only."); return 0; }
    if (!dn && !n) return 1;
    if (n > dn && !room(n - dn)) return 0;
    keep = histroom((dn ? dn + 7ul : 0) + (n ? n + 7ul : 0));
    if (!keep) {
        if (ask("Nightjar", "That's too big a change to undo later.\nDo it anyway?", "&Do it|&Cancel", 0, 0)) return 0;
        e->upos = e->uend = 0; e->usave = NONE;
    }
    if (dn) { if (keep) record(2, pos, W->seg, pos, dn); takeout(pos, dn); }
    if (n) { if (keep) record(dn ? 5 : 1, pos, sseg, soff, n); putin(pos, sseg, soff, n); }
    e->cur = pos + n; e->anc = NONE; e->merge = 0; touched(); return 1;
}
static void undo(int redo) {
    struct rec r; u16 o, n = 0;
    if (e->ro) return;
    for (;;) {
        if (!redo) { if (!e->upos) break; o = e->upos - total(e->upos - 2); }
        else { if (e->upos >= e->uend) break; o = e->upos; }
        getr(o, &r); if (redo && n && !(r.t & 4)) break;
        if (!(r.t & 1) == !redo) { if (!room(r.n)) break; putin(r.pos, W->seg2, o + 5, r.n); e->cur = r.pos + r.n; } else { takeout(r.pos, r.n); e->cur = r.pos; }
        e->upos = redo ? o + r.n + 7 : o; n++;
        if (!redo && !(r.t & 4)) break;
    }
    e->anc = NONE; e->merge = 0;
    if (n) { touched(); show(); } else xsay(redo ? "Nothing to redo." : "Nothing left to undo.");
}

/* ---- selecting ---- */
static u16 selat, seln;
static int sel(void) { selat = e->cur; seln = 0; if (e->anc == NONE || e->anc == e->cur) return 0; selat = e->anc < e->cur ? e->anc : e->cur; seln = (e->anc < e->cur ? e->cur : e->anc) - selat; return 1; }
static int isword(u8 k) { return k >= 128 || k == '\'' || k == '_' || (k >= '0' && k <= '9') || (up(k) >= 'A' && up(k) <= 'Z'); }
static u16 wordleft(u16 o) { while (o && !isword(at(o - 1))) o--; while (o && isword(at(o - 1))) o--; return o; }
static u16 wordright(u16 o) { while (o < e->len && isword(at(o))) o++; while (o < e->len && !isword(at(o))) o++; return o; }

/* ---- typing: letters in a row become one step to undo, a word at a time ---- */
static void typed(int c) {
    static u8 b; struct rec r; u16 o, t; b = c;
    if (sel()) { change(selat, seln, myseg(), (u32)&b, 1); return; }
    if (e->merge == 1 && !e->ro && e->upos && e->upos == e->uend && e->upos != e->usave && c != '\n' && e->upos < e->ucap && room(1)) {
        t = total(e->upos - 2); o = e->upos - t; getr(o, &r);
        if ((r.t & 3) == 1 && r.pos + r.n == e->cur && !(c != ' ' && at(e->cur - 1) == ' ')) {
            r.n++; t++; setfs(W->seg2); fput(o, &r, 5); fput(e->upos - 2, &b, 1); fput(e->upos - 1, &t, 2); setfs(W->seg);
            e->uend = ++e->upos; putin(e->cur++, myseg(), (u32)&b, 1); touched(); return;
        }
    }
    if (change(e->cur, 0, myseg(), (u32)&b, 1)) e->merge = c != '\n';
}
static void erase(int back) {
    struct rec r; u16 o, t, p;
    if (sel()) { change(selat, seln, 0, 0, 0); return; }
    if (back ? !e->cur : e->cur >= e->len) return;
    p = e->cur - back;
    if (e->merge == 2 && !e->ro && e->upos && e->upos == e->uend && e->upos != e->usave && e->upos < e->ucap && at(p) != '\n') {
        t = total(e->upos - 2); o = e->upos - t; getr(o, &r);
        if ((r.t & 3) == 2 && r.pos == p + back) {
            u16 q = back ? 0 : r.n; r.n++; r.pos = p; t++;
            setfs(W->seg2); if (back) fmove(o + 6, o + 5, r.n - 1); fput(o, &r, 5); setfs(W->seg); fcopy(W->seg2, o + 5 + q, W->seg, p, 1);
            setfs(W->seg2); fput(e->upos - 1, &t, 2); setfs(W->seg);
            e->uend = ++e->upos; takeout(p, 1); e->cur = p; touched(); return;
        }
    }
    if (change(p, 1, 0, 0, 0)) e->merge = 2;
}

/* ---- the clipboard ----
   Shared by every Nightjar window.  DOSBox-X also answers the calls that DOS
   programs once used to reach the Windows clipboard, so text goes both ways. */
static u16 clipseg, clipn;
static int winclip(int f) { R.dx = 7; bios(0x2F, 0x1700 + f); return R.ax & 0xFFFF; }
static int haswin(void) { return winclip(0) != 0x1700 && winclip(1); }
static int copy(void) {
    u32 i, a, o = 0, lines = 0; u16 s; static const u8 crlf[2] = { 13, 10 };
    if (!sel()) { xsay("Select something first: hold Shift and use the arrows, or drag."); return 0; }
    if (!(s = dalloc(seln / 16 + 1))) { xsay("Not enough memory to copy that."); return 0; }
    dfree(clipseg); clipseg = s; clipn = seln; fcopy(s, 0, W->seg, selat, seln);
    setfs(clipseg); for (i = 0; i < clipn; i++) lines += at(i) == '\n';
    if (clipn + lines < 65000 && haswin()) {
        if ((s = dalloc((clipn + lines) / 16 + 1))) {
            setfs(clipseg);
            for (i = a = 0; i <= clipn; i++) if (i == clipn || at(i) == '\n') {
                fcopy(s, o, clipseg, a, i - a); o += i - a; a = i + 1;
                if (i < clipn) fcopy(s, o, myseg(), (u32)crlf, 2), o += 2;
            }
            setfs(s); *(FS u8 *)o = 0;
            winclip(2); R.es = s; R.bx = 0; R.si = 0; R.cx = o + 1; winclip(3); dfree(s);
        }
        winclip(8);
    }
    setfs(W->seg); return 1;
}
static void paste(void) {
    u16 s = 0, n = 0; u32 i, got; u8 k;
    if (haswin()) {
        got = winclip(4); if ((u16)R.dx == 7 && !got) R.dx = 0;
        if ((u16)R.dx || got > 64000) { winclip(8); xsay("There's too much on the clipboard for one page."); return; }
        if (got && (s = dalloc(got / 16 + 2))) {
            R.es = s; R.bx = 0;
            if (winclip(5)) { setfs(s); for (i = 0; i < got && (k = at(i)); i++) if (k != 13 && k != 26) *(FS u8 *)(u32)n++ = k; setfs(W->seg); }
        }
        winclip(8);
    }
    if (n) { sel(); change(selat, seln, s, 0, n); } 
    else if (clipn) { sel(); change(selat, seln, clipseg, 0, clipn); }
    else xsay("The clipboard is empty.");
    dfree(s);
}

/* ---- finding ---- */
static char fnd[42], with[42];
static long look(u32 from, u32 to) {                             /* first match that starts and ends between from and to */
    int l = slen(fnd), i; char a = lowc(fnd[0]);
    if (l) for (; from + l <= to; from++) if (lowc(at(from)) == a) { for (i = 1; i < l && lowc(at(from + i)) == lowc(fnd[i]); i++); if (i == l) return from; }
    return -1;
}
static int askfind(const char *title) {
    char t[42]; int i; scpy(t, fnd);
    if (sel() && seln < 40) { for (i = 0; i < seln && at(selat + i) >= ' '; i++) t[i] = at(selat + i); if (i == seln) t[i] = 0; else scpy(t, fnd); }
    if (ask(title, "Find what? Capitals don't matter.", "&Find|&Cancel", t, 256 + 40) || !t[0]) return 0;
    scpy(fnd, t); return 1;
}
static void findnext_(void) {
    char m[70]; u32 s; long o; sel(); s = seln ? selat + 1 : e->cur; o = look(s, e->len);
    if (o < 0 && (o = look(0, e->len)) >= 0) xsay("Back to the top of the page.");
    if (o < 0) { fmt(m, "Can't find \"%s\".", fnd); xsay(m); return; }
    e->anc = o; e->cur = o + slen(fnd); e->merge = 0; show();
}
static void find(void) { if (askfind("Find")) findnext_(); }
static void count(const char *f, int n) { char m[60]; fmt(m, f, n, n == 1 ? "" : "s"); xsay(m); }
static void replace(void) {
    int r, fl, rl, n = 0; long o, first, last; u32 p, lim; u16 s; char m[120];
    if (e->ro) { xsay("This page is open for reading only."); return; }
    if (!askfind("Replace") || ask("Replace", "Replace it with? Leave this empty to remove it.", "&Next|&Cancel", with, 256 + 40)) return;
    fl = slen(fnd); rl = slen(with); fmt(m, "Change \"%s\"\nto \"%s\"?", fnd, with);
    r = ask("Replace", m, "&One by one|&All of them|&Cancel", 0, 0); if (r < 0 || r == 2) return;
    if (r == 0) {
        int again = 0; sel(); p = lim = selat;                   /* from here to the end, then from the top back to here */
        for (;;) {
            if ((o = look(p, again ? lim : e->len)) < 0) { if (again) break; again = 1; p = 0; continue; }
            e->cur = o; e->anc = o + fl; e->merge = 0; show(); e->top = rowof(o); 
            r = ask("Replace", "Change this one?", "&Yes|&Skip|S&top", 0, 0); if (r < 0 || r == 2) break;
            if (r) { p = o + fl; continue; }
            if (!change(o, fl, myseg(), (u32)with, rl)) break;
            n++; p = o + rl; if (o < lim) lim += rl - fl;
        }
        e->anc = NONE; show(); count("Changed %d place%s.", n); return;
    }
    for (first = last = -1, p = 0; (o = look(p, e->len)) >= 0; p = o + fl, n++) { if (first < 0) first = o; last = o + fl; }
    if (!n) { fmt(m, "Can't find \"%s\".", fnd); xsay(m); return; }
    if ((long)e->len + (long)n * (rl - fl) > (long)FULL) { xsay("That would make the page too long."); return; }
    p = last - first + (long)n * (rl - fl);                      /* build the new middle on the side, then swap it in as one step */
    if (!(s = dalloc(p / 16 + 1))) { xsay("Not enough memory for that. Close a window first."); return; }
    for (p = first, lim = 0; (o = look(p, last)) >= 0; p = o + fl) { fcopy(s, lim, W->seg, p, o - p); lim += o - p; fcopy(s, lim, myseg(), (u32)with, rl); lim += rl; }
    r = change(first, last - first, s, 0, lim); dfree(s); show(); if (r) count("Changed %d place%s. Ctrl+Z takes it back.", n);
}
static void gotoline(void) {
    char t[8]; const char *p; u32 n = 0, o; t[0] = 0; if (ask("Go to line", "Which line number?", "&Go|&Cancel", t, 5)) return;
    for (p = t; *p >= '0' && *p <= '9'; p++) n = n * 10 + *p - '0';
    if (!n || *p) return;
    for (o = 0; --n && o < e->len; ) while (o < e->len && at(o++) != '\n');
    e->cur = o; e->anc = NONE; e->merge = 0; show();
}

/* ---- files ---- */
int nopen(struct win *w, const char *path) {
    int h, got, i, n, cr = 0, lf = 0; u32 sz = 0;
    e = &w->u.e; e->anc = e->lastw = NONE; e->stale = 1; W = w;
    if (path) {
        if (path != e->path) scpy(e->path, path);
        if ((h = fopen_(path)) >= 0) { R.bx = h; R.cx = R.dx = 0; dos(0x4202); sz = (u32)(u16)R.dx << 16 | (u16)R.ax; fclose_(h); }
    }
    e->cap = sz + 8000 > FULL ? FULL + 2 : sz + 8000; e->ucap = HIST < 8000 ? HIST : 8000; w->seg = dalloc(e->cap / 16 + 1); w->seg2 = w->seg ? dalloc(e->ucap / 16 + 1) : 0;
    if (!w->seg2) { xclose(w); xsay("Not enough memory for Nightjar. Close a window first."); return 0; }
    if (path && (h = fopen_(path)) >= 0) {
        while ((got = fread_(h, buf, 512)) > 0) {
            for (i = n = 0; i < got; i++) { if (!buf[i]) e->ro = 1; if (buf[i] == 13) cr = 1; if (buf[i] == 10) lf = 1; if (buf[i] != 13 && buf[i] != 26) buf[n++] = buf[i]; }
            if ((u32)e->len + n > e->cap - 2) { n = e->cap - 2 - e->len; e->ro = 1; }
            setfs(w->seg); fput(e->len, buf, n); e->len += n; if (e->len >= e->cap - 2) break;
        }
        fclose_(h); e->lf = lf && !cr;                           /* a file from Linux or the web keeps its line endings */
        if (e->ro) xsay("Open for reading only: it's too long or isn't plain text.");
    }
    begin(w); return 1;
}
int nsave(struct win *w, int as) {
    char in[84]; int h, n = 0, ok = 1; u32 i; u8 c; begin(w);
    if (e->ro) { xsay("This page is open for reading only."); return 0; }
    if (as || !e->path[0]) {
        scpy(in, e->path[0] ? e->path : startdir); if (!e->path[0]) scat(in, "PAGE.TXT");
        if (ask("Save as", "Save this page as:", "&Save|&Cancel", in, 256 + 78) || !in[0]) return 0;
        if (in[1] != ':') { if (slen(in) + slen(startdir) > 78) return 0; scpy(dtext, in); scpy(in, startdir); scat(in, dtext); }
        if (icmp(in, e->path) && exists(in)) { fmt(dtext, "%s\nalready exists. Replace it?", in); if (ask("Save as", dtext, "&Replace|&Cancel", 0, 0)) return 0; }
    } else scpy(in, e->path);
    if ((h = fcreate(in)) < 0) { tell("Save", "DOS can't write a file by that name there."); return 0; }
    for (i = 0; i < e->len; i++) {
        setfs(w->seg); c = at(i); if (c == '\n' && !e->lf) buf[n++] = 13;
        buf[n++] = c; if (n > 508) { ok &= fwrite_(h, buf, n) == n; n = 0; }
    }
    ok &= fwrite_(h, buf, n) == n; fclose_(h);
    if (!ok) { tell("Save", "The disk filled up before the page was saved.\nTry another drive."); return 0; }
    scpy(e->path, in); e->dirty = 0; e->usave = e->upos; e->merge = 0; w->dirty = 1; xrefresh(); begin(w);
    fmt(dtext, "Saved %s", in); dtext[70] = 0; xsay(dtext); return 1;
}
static void openask(void) {
    char in[84]; int i; const char *p;
    for (scpy(in, e->path[0] ? e->path : startdir), i = slen(in); i && in[i - 1] != '\\'; i--); 
    in[i] = 0; if (ask("Open", "Open which file?", "&Open|&Cancel", in, 78) || !in[0]) return;
    if (in[1] != ':') { if (slen(in) + slen(startdir) > 78) return; scpy(dtext, in); scpy(in, startdir); scat(in, dtext); }
    for (p = in; *p; p++) if (*p == '*' || *p == '?') break;
    if (*p || !exists(in)) { tell("Open", "There's no file by that name."); return; }
    xopen(in); W = 0;
}

/* ---- menus ---- */
static const char *const names[4] = { "&File", "&Edit", "&Search", "&View" };
static const char *const mfile[] = { "New page       Ctrl+N", "Open...        Ctrl+O", "Save           Ctrl+S", "Save as...", "Close          F4" };
static const char *const medit[] = { "Undo           Ctrl+Z", "Redo           Ctrl+Y", "Cut            Ctrl+X", "Copy           Ctrl+C", "Paste          Ctrl+V", "Select all     Ctrl+A", "Time and date  Ctrl+D" };
static const char *const mfind[] = { "Find...        Ctrl+F", "Find next      Ctrl+G", "Replace...     Ctrl+R", "Go to line...  Ctrl+L" };
static const char *const mview[4][2] = { { "Word wrap: on    Ctrl+W", "Line numbers: off" }, { "Word wrap: off   Ctrl+W", "Line numbers: off" }, { "Word wrap: on    Ctrl+W", "Line numbers: on" }, { "Word wrap: off   Ctrl+W", "Line numbers: on" } };
static const char *const *const menus[3] = { mfile, medit, mfind };
static const u8 sizes[4] = { 5, 7, 4, 2 };
static void docmd(int c) {
    int i; char t[40]; struct win *w = W;
    switch (c) {
        case 0: xopen(0); W = 0; return; case 1: openask(); return; case 2: nsave(w, 0); return; case 3: nsave(w, 1); return; case 4: xclose(w); W = 0; return;
        case 10: undo(0); return; case 11: undo(1); return;
        case 12: if (e->ro) { change(0, 1, 0, 0, 0); return; } if (copy()) sel(), change(selat, seln, 0, 0, 0); break;
        case 13: if (copy()) xsay("Copied."); return;
        case 14: paste(); break;
        case 15: e->anc = 0; e->cur = e->len; e->merge = 0; w->dirty = 1; return;
        case 16: xtime(); fmt(t, "%d:%02d %s %d/%d/%d", now.h % 12 ? now.h % 12 : 12, now.m, now.h < 12 ? "AM" : "PM", now.mo, now.d, now.y); sel(); change(selat, seln, myseg(), (u32)t, slen(t)); break;
        case 20: find(); return; case 21: if (fnd[0]) findnext_(); else find(); return; case 22: replace(); return; case 23: gotoline(); return;
        case 30: case 31: cfg.view ^= c - 29; for (i = 0; i < MAXW; i++) if (wins[i].used && wins[i].app == AP_NIGHT) wins[i].dirty = 1, wins[i].u.e.lastw = NONE; return;
    }
    show();
}
void nmenu(struct win *w, int m) {
    static const char *const title[4] = { "File", "Edit", "Search", "View" }; int r, i;
    begin(w);
    for (;;) {
        r = xmenu(title[m], m < 3 ? menus[m] : mview[cfg.view & 3], sizes[m], w->x + 1 + w->b[m].x, w->y + 2 + w->b[m].y); begin(w);
        if (r == -2) m = (m + 3) & 3; else if (r == -3) m = (m + 1) & 3;
        else if (r == -4) { for (i = 0; i < 4; i++) if (i != m && w->b[i].y == w->b[m].y && mx - w->x - 1 >= w->b[i].x && mx - w->x - 1 < w->b[i].x + w->b[i].w) break; if (i == 4) return; m = i; }
        else break;
    }
    if (r >= 0) docmd(m * 10 + r);
}

/* ---- keys and mouse ---- */
int nkey(struct win *w, int k) {
    static const s8 ctl[27] = { -1, 15, -1, 13, 16, -1, 20, 21, -1, -1, -1, -1, 23, -1, 0, 1, -1, -1, 22, 2, -1, -1, 14, 30, 12, 11, 10 };
    int i, sh, moved = 1; u32 r, c; long n; u16 was, want;
#ifdef FUZZ
    if (k == 20) { void nfuzz(struct win *); nfuzz(w); return 1; }
#endif
    begin(w); sh = xshift(0); was = c = e->cur;
    if (k > 0 && k < 27 && ctl[k] >= 0) { docmd(ctl[k]); return 1; }
    switch (k) {
        case K_LT: if (!sh && sel()) c = selat; else if (c) c--; break;
        case K_RT: if (!sh && sel()) c = selat + seln; else if (c < e->len) c++; break;
        case 0x173: c = wordleft(c); break;
        case 0x174: c = wordright(c); break;
        case 0x177: c = 0; break;
        case 0x175: c = e->len; break;
        case K_UP: case K_PGUP: case K_DN: case K_PGDN:
            r = rowof(c); i = colof(r, c); if (e->want > i) i = e->want;
            want = i;
            if (k == K_UP && !r && !sh && !c) return 0;          /* already at the very start: up to the menus */
            for (i = k == K_UP || k == K_DN ? 1 : rows - 1; i > 0; i--) {
                if (k == K_UP || k == K_PGUP) { if (!r) { want = 0; break; } r = rowof(r - 1); }
                else { if ((n = nextrow(r)) < 0) { want = 9999; break; } r = n; }
            }
            c = offat(r, want); if (want == 9999) want = 0;
            moved = 2; break;
        case K_HOME: c = rowof(c); break;
        case K_END: c = rowend(rowof(c)); break;
        default: moved = 0;
    }
    if (moved) {
        if (sh) { if (e->anc == NONE) e->anc = was; } else e->anc = NONE;
        e->cur = c; e->want = moved == 2 ? want : 0; if (e->anc == c) e->anc = NONE;
        e->merge = 0; show(); return 1;
    }
    if (k == K_ESC) { if (!sel()) return 0; e->anc = NONE; w->dirty = 1; return 1; }
    if (k == K_BS || k == K_DEL) erase(k == K_BS);
    else if (k == 127 || k == 0x193) { if (!sel()) { u16 o = k == 127 ? wordleft(e->cur) : wordright(e->cur); if (k == 127) change(o, e->cur - o, 0, 0, 0); else { o -= e->cur; change(e->cur, o, 0, 0, 0); } } else erase(1); }
    else if (k == K_ENTER) typed('\n');
    else if (k > 31 && k < 256) typed(k);
    else return 0;
    show(); return 1;
}
void nmouse(struct win *w, int x, int y, int held) {
    static u8 bar, lx, ly; long n; u32 o; int i;
    begin(w); y -= w->btop;
    if (!held) { bar = x >= w->w - 3 && y < rows; if (y >= rows) { bar = 2; return; } }
    else if (bar == 2 || (mx == lx && my == ly && y >= 0 && y < rows)) return;
    lx = mx; ly = my; w->dirty = 1; e->merge = 0;
    if (bar) { if (y < 0) y = 0; if (y >= rows) y = rows - 1; e->top = rowof(rows > 1 ? (u32)y * e->len / (rows - 1) : 0); if (y == rows - 1) for (i = 1; i < rows && e->top; i++) e->top = rowof(e->top - 1); return; }
    if (y < 0) { if (e->top) e->top = rowof(e->top - 1); y = 0; }
    o = e->top; if (y >= rows) { if ((n = nextrow(o)) >= 0) o = e->top = n; y = rows - 1; }
    while (y-- > 0 && (n = nextrow(o)) >= 0) o = n;
    x -= numw + 1; if (x < 0) x = 0; o = offat(o, x + e->left); e->want = 0;
    if (!held && mdouble) { e->anc = o; while (e->anc && isword(at(e->anc - 1))) e->anc--; while (o < e->len && isword(at(o))) o++; e->cur = o; bar = 2; return; }
    if (held || xshift(1)) { if (e->anc == NONE) e->anc = e->cur; } else e->anc = NONE;
    e->cur = o;
}

/* ---- drawing ---- */
void ndraw(struct win *w) {
    struct win *was = W; int y, c, a, foc, left; long o, n; u32 p, z; u16 line; char b[80];
    xbuttons(w, names, 4); begin(w); foc = xfocused(w);
    if (e->lastw != w->w || e->lasth != w->h) { e->lastw = w->w; e->lasth = w->h; show(); w->dirty = 0; }
    left = e->left; fill(0, w->btop, cw, ch, ' ', A(TEXT, PANEL)); sel(); o = e->top; line = numw ? lineat(o) : 0;
    for (y = w->btop; y < w->btop + rows && o >= 0; y++, o = n) {
        n = nextrow(o); z = n < 0 ? e->len : n; c = 0;
        if (numw) { if (!o || at(o - 1) == '\n') strf(0, y, A(LINE, PANEL), "%5d", line); if (n > 0 && at(n - 1) == '\n') line++; }
        for (p = o; ; p++) {
            u8 k = p < z ? at(p) : ' '; int nc = step(c, k), i;
            if (p >= z && !(n < 0 && p == e->cur)) break;
            a = p >= selat && p < selat + seln ? A(BG, TEAL) : A(TEXT, PANEL);
            for (i = c; i < nc && i - left < wid + 1; i++) if (i >= left) put(numw + 1 + i - left, y, k < 32 ? ' ' : k, i == c && p == e->cur && foc && !w->zone ? A(BG, ACC) : a);
            if (p >= z || (c = nc) - left > wid) break;
        }
    }
    y = w->btop; a = e->top * (u32)rows / (e->len + 1u); if (e->top || o >= 0) {        /* where we are in the page */
        n = o < 0 ? e->len : o; c = (n - e->top) * rows / (e->len + 1u); if (c < 1) c = 1; if (o < 0) a = rows - c;
        for (n = 0; n < rows; n++) put(cw - 1, y + n, n >= a && n < a + c ? 0xDB : 0xB3, A(n >= a && n < a + c ? ACCD : LINE, PANEL));
    }
    y = ch - 1; fill(0, y, cw, 1, ' ', A(DIM, BAR));
    a = strf(1, y, A(TEXT, BAR), "Line %d, column %d", lineat(e->cur), colof(rowof(e->cur), e->cur) + 1) + 3;
    if (seln) fmt(b, "%d selected", seln); else fmt(b, "%d word%s", e->words, e->words == 1 ? "" : "s");
    if (a + slen(b) < cw) a = str(a, y, b, A(seln ? TEAL : DIM, BAR)) + 3;
    scpy(b, e->ro ? "Reading only" : e->dirty ? "Not saved" : e->path[0] ? "Saved" : ""); if (a + slen(b) < cw) str(cw - slen(b) - 1, y, b, A(e->dirty ? ACC : DIM, BAR));
    begin(was);
}
void ntick(struct win *w) {                                      /* count words a little at a time */
    struct win *was = W; int i, in; if (!w->u.e.stale) return;
    begin(w); if (!e->wpos) e->wacc = 0;
    for (i = 0; i < 800 && e->wpos < e->len; i++) { in = at(e->wpos) > ' '; if (in && (!e->wpos || at(e->wpos - 1) <= ' ')) e->wacc++; e->wpos++; }
    if (e->wpos >= e->len) { e->stale = 0; if (e->words != e->wacc) { e->words = e->wacc; w->dirty = 1; } }
    begin(was);
}

#include "term.h"

#ifdef FUZZ
/* test build: random edits, then check that undo and redo are exact */
static u32 sum(void) { u32 h = 2166136261u, i; for (i = 0; i < e->len; i++) h = (h ^ at(i)) * 16777619u; return h; }
void nfuzz(struct win *w) {
    int t, i, j, bad = 0, lost = 0; u32 h0, h1; char m[80]; static char s[40]; int f = fcreate("FUZZ.TXT"); rng = 5; begin(w);
    for (t = 0; t < 60; t++) {
        e->upos = e->uend = 0; e->usave = NONE; h0 = sum(); for (i = 0; i < 40; i++) s[i] = "ab c\nde f"[rnd(10)];
        for (i = 0; i < 60; i++) {
            if (!rnd(4)) e->cur = rnd(e->len + 1), e->merge = 0;
            e->anc = rnd(5) ? NONE : rnd(e->len + 1);
            switch (rnd(8)) { case 0: case 1: case 2: for (j = rnd(20); j; j--) typed(s[rnd(40)]); break; case 3: for (j = rnd(9); j; j--) erase(1); break; case 4: for (j = rnd(9); j; j--) erase(0); break;
                case 5: sel(); if (seln < 200) change(selat, seln, myseg(), (u32)s, rnd(40)); break; case 6: undo(0); break; case 7: undo(1); }
            { u16 k, L = 1; for (k = 0; k < e->cur; k++) L += at(k) == '\n'; if (lineat(e->cur) != L) bad |= 4; }
        }
        h1 = sum(); if (e->usave != NONE) lost++;
        while (e->uend > e->upos) { undo(1); } h1 = sum();
        while (e->upos) undo(0);
        if (sum() != h0) bad |= HIST < 8000 ? 0 : 1;
        while (e->upos < e->uend) undo(1);
        if (sum() != h1) bad |= 2;
        fmt(m, "round %d len %u undo %u bad %d\r\n", t, e->len, e->uend, bad); fwrite_(f, m, slen(m));
    }
    fclose_(f); xsay("fuzz done");
}
#endif
