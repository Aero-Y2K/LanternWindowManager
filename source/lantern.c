/* ============================================================================
   LANTERN.EXE  -  a tiling, keyboard-first desktop for DOS, with a file sorter
   Project fireflies, 2026.          Build: ./build.sh  (GCC and binutils)

   One 16-bit .EXE file.  Real mode, text mode, no libraries, no DOS extender.
   Needs a 386, VGA and DOS 3.3 or later (DOSBox is all of those).

     base.h    start-up, interrupts, far memory, coroutines, printf
     share.h   what both halves of the program agree on
     ui.h      screen, themes, keyboard, mouse, speaker, tiling, pop-ups
     sorter.h  seven sorting algorithms and the topic sorter
     apps.h    files, editor, clock, fireflies, snake, welcome
     night.c   Nightjar, the bigger editor (in a second code segment)
     term.h    the DOS prompt window (in that second segment too)
     docs.h    the sample papers (made from papers.txt by docs.py)
   ========================================================================= */
#include "base.h"
#include "share.h"
#include "ui.h"
#include "sorter.h"
#include "apps.h"
#include "docs.h"

/* ---- opening and closing ---- */
static void nomem(struct win *w) { detach(w); alert("LANTERN", "Not enough memory for another window.\nClose one and try again."); }
static struct win *openfiles(const char *path) {
    struct win *w = attach(AP_FILES); if (!w) return 0;
    if (!(w->seg = dalloc(FILEPARAS))) { nomem(w); return 0; }
    scpy(w->u.f.path, path); filesload(w); return w;
}
static struct win *opensort(const char *path, int deck) {
    struct win *w = attach(AP_SORT); if (!w) return 0;
    if (!(w->seg = dalloc(SORTPARAS))) { nomem(w); return 0; }
    scpy(w->u.s.path, path); w->u.s.deck = deck; w->u.s.alg = AL_QUICK; w->u.s.speed = 1; sortload(w); return w;
}
static int istext(const struct win *w) { return w->app == AP_EDIT || w->app == AP_NIGHT; }
static int unsaved(void) { int i, n = 0; for (i = 0; i < MAXW; i++) n += wins[i].used && istext(&wins[i]) && wins[i].u.e.dirty; return n; }
static void closewin(struct win *w) {
    int back; if (!w) return;
    back = w->app == AP_TERM && w->ws == ws ? w->u.t.from : 0;
    if (istext(w) && w->u.e.dirty) {
        int r = dialog(appname[w->app], "This page has changes that aren't saved.", "&Save|&Throw away|&Cancel", 0, 0);
        if (r < 0 || r == 2 || (r == 0 && !(w->app == AP_EDIT ? edsave(w, 0) : nsave(w, 0)))) return;
    }
    if (w->app == AP_SORT) costop(w);
    dfree(w->seg); if (w->app == AP_SORT || w->app == AP_NIGHT) dfree(w->seg2);
    if (w->app == AP_SORT) dfree(w->seg3);
    detach(w); if (back && root[ws] < 0 && root[back - 1] >= 0) gows(back - 1);      /* its own desktop is empty now */
}
static struct win *opennight(const char *path) { struct win *w = attach(AP_NIGHT); return w && nopen(w, path) ? w : 0; }
static const char *editoritem(int i) { return i ? "Editor     small and simple" : "Nightjar   menus, undo, find"; }
static void openwith(const char *path) {                  /* ask which editor, unless it's already open in one */
    int i; char t[40]; const char *n = path, *p;
    for (i = 0; i < MAXW; i++) if (wins[i].used && istext(&wins[i]) && !icmp(wins[i].u.e.path, path)) { gows(wins[i].ws); setfocus(i); say("That one is already open. Here it is."); return; }
    for (p = path; *p; p++) if (*p == '\\') n = p + 1;
    fmt(t, "Open %s with", n); i = pick(t, editoritem, 2, cfg.ed & 1); if (i < 0) return;
    cfg.ed = i; if (i) openedit(path); else opennight(path);
}
/* what Nightjar may ask of the desktop: see share.h */
int xdialog(const char *title, const char *text, const char *btns, char *in, int max) { D.fresh = in && max > 255; return dialog(title, text, btns, in, max & 255); }
static const char *const *xitems; static const char *xitem(int i) { return xitems[i]; }
int xmenu(const char *title, const char *const *items, int n, int x, int y) { int r; xitems = items; P.drop = 1; P.dx = x; P.dy = y; r = pick(title, xitem, n, 0); P.drop = 0; return r; }
void xsay(const char *s) { say("%s", s); }
void xbuttons(struct win *w, const char *const *names, int n) { int i; (void)w; btnstart(); for (i = 0; i < n; i++) btn(i, names[i]); btnend(); }
int xfocused(struct win *w) { return isfocused(w); }
void xrefresh(void) { refreshfiles(); }
void xclose(struct win *w) { closewin(w); }
void xtime(void) { gettime(); }
int xshift(int click) { return click ? shifted() : shiftkey(); }
struct win *xopen(const char *path) { return opennight(path); }
void xframe(struct win *w) { setgs(bbseg); drawwin(w); flush(); }
void xguard(int done) {                     /* intr() keeps its stack pointer in one fixed place */
    static u32 sv[2];
    if (done) asm volatile("movl %0,%%cs:isave\n movl %1,%%cs:isave+4" : : "r"(sv[0]), "r"(sv[1]));
    else asm volatile("movl %%cs:isave,%0\n movl %%cs:isave+4,%1" : "=r"(sv[0]), "=r"(sv[1]));
}
static void openrace(void) {
    static const u8 al[4] = { AL_BUBBLE, AL_SHELL, AL_MERGE, AL_QUICK }; struct win *w[4]; int i, n;
    for (i = 0; i < NCO; i++) if (co[i].w) { say("Let the sorters that are running finish first."); return; }
    for (i = n = 0; i < MAXW; i++) n += !wins[i].used;
    if (n < 4) { say("A race needs four windows. Close a few first (F4)."); return; }
    for (n = 0; n < NWS && root[n] >= 0; n++);
    if (n == NWS) { say("A race needs an empty desktop. Close a few windows first."); return; }
    gows(n);
    for (i = 0; i < 4; i++) {
        if (i) { splitnext = i == 1 ? 1 : 2; focus[ws] = widx(w[i == 3 ? 1 : 0]); }
        if (!(w[i] = opensort(startdir, 1))) return;
        w[i]->u.s.alg = al[i];
    }
    setfocus(widx(w[0])); racego();
}
static void samples(void) {
    char dir[80], p[96]; const char *q = papers, *n; int h, l, made = 0, skip = 0;
    fmt(dir, "%sPAPERS", startdir);
    if (!exists(dir)) {
        scpy(dtext, "This makes a folder called PAPERS with 25 short\npages in it: recipes, letters, logs and lists,\nall mixed up. Sort them by topic to see if the\ncomputer can tell which belong together.");
        if (!confirm("Sample papers", "&Make them")) return;
        if (!fmkdir(dir)) { alert("Sample papers", "This folder can't be written to."); return; }
        while (*q) {
            n = q; q += slen(q) + 1; l = slen(q); fmt(p, "%s\\%s", dir, n);
            if (exists(p)) skip++;
            else if ((h = fcreate(p)) >= 0) {
                fwrite_(h, q, l); fwrite_(h, "\r\n", 2);
                R.bx = h; R.cx = 0x4800 + made * 97; R.dx = (4 + made * 7 % 9) << 9 | (1 + made * 5 % 12) << 5 | (1 + made * 11 % 28); dos(0x5701);
                fclose_(h); made++;
            }
            q += l + 1;
        }
        refreshfiles();
    }
    scat(dir, "\\"); opensort(dir, 0); (void)skip;
    if (made) say("25 papers, shuffled. Press S to sort or P for piles by topic.");
}

/* ---- running other programs ---- */
static void setcwd(const char *dir) {
    char d[70]; int l; scpy(d, dir); l = slen(d); if (l > 3 && d[l - 1] == '\\') d[l - 1] = 0;
    R.dx = up(d[0]) - 'A'; dos(0x0E00); R.dx = (u32)d; dos(0x3B00);
}
static void getcwd_(char *d) {
    dos(0x1900); d[0] = 'A' + (R.ax & 0xFF); d[1] = ':'; d[2] = '\\'; d[3] = 0; R.dx = 0; R.si = (u32)(d + 3); dos(0x4700);
    if (d[3]) scat(d, "\\");
}
static void vector(int n, void (*f)(void)) { u16 c; asm("movw %%cs,%0" : "=r"(c)); R.ax = 0x2500 | n; R.dx = (u32)f; R.es = R.ds = c; intr(0x21, &R); R.es = 0; }
static void vectors(void) { vector(0x24, int24); vector(0x23, int23); }
static u16 bios9[2];
static void setold9(void) { asm volatile("movw %w0,%%cs:old9\n movw %w1,%%cs:old9+2\n movw $0,%%cs:heldl" : : "r"((u32)bios9[0]), "r"((u32)bios9[1])); }
static void hook9(int on) {
    if (on) { R.es = 0; R.ax = 0x3509; R.ds = myseg(); R.es = R.ds; intr(0x21, &R); bios9[0] = R.bx; bios9[1] = R.es; R.es = 0; setold9(); vector(9, int9); }
    else { R.ax = 0x2509; R.dx = bios9[0]; R.ds = R.es = bios9[1]; intr(0x21, &R); R.es = 0; }
}
static int runshell(const char *cmd) {                             /* COMMAND.COM /C cmd, or a prompt if cmd is 0 */
    static u16 pb[7]; static u8 tail[40]; int e, l = 0;
    if (cmd) { fmt((char *)tail + 1, " /C %s", cmd); l = slen((char *)tail + 1); }
    tail[0] = l; tail[l + 1] = 13;
    pb[0] = 0; pb[1] = (u16)(u32)tail; pb[2] = myseg(); pb[3] = pb[5] = 0x5C; pb[4] = pb[6] = psp;
    hook9(0); R.dx = (u32)comspec; R.bx = (u32)pb; e = dos(0x4B00);
    setgs(bbseg); vectors(); hook9(1); return e;
}
/* DOSBox remembers what was in each folder and misses files that Windows adds
   later.  Its RESCAN command makes it look again; plain DOS ignores this. */
static void rescan(const char *dir) { if (!comspec[0]) return; setcwd(dir); runshell("RESCAN >NUL"); setcwd(startdir); }
static void runprog(const char *dir, const char *name) {
    int e;
    if (!comspec[0]) { alert("DOS", "I can't find COMMAND.COM, so programs can't start."); return; }
    sndoff(); bios(0x10, 3); setcwd(dir);
    if (!name) { R.dx = (u32)"\r\n  LANTERN is waiting. Type EXIT to go back.\r\n$"; dos(0x0900); }
    e = runshell(name);
    if (name && !e) { R.dx = (u32)"\r\nPress a key to go back to LANTERN.$"; dos(0x0900); while (getkey()); while (!getkey()); }
    rescan(dir); sndinit(); videoinit(); mouseinit(); refreshfiles();
    if (e) alert("DOS", "That program wouldn't start. It may need more\nmemory than is free. Close some windows first.");
}

void xchild(int stage, char *path) {
    if (!stage) { sndoff(); setcwd(path); hook9(0); return; }
    setgs(bbseg); vectors(); hook9(1); getcwd_(path); setcwd(startdir);
    if (stage == 2) { sndinit(); videoinit(); mouseinit(); }
    alldirty = 1;
}
void xprompt(const char *path) { runprog(path, 0); }

/* ---- menus ---- */
static const char *openitem(int i) { static const char *const t[] = { "Files", "Sorter", "Sorting race", "New note", "Nightjar", "Clock", "Fireflies", "Games", "Welcome and keys", "DOS prompt" }; return t[i]; }
static const char *gameitem(int i) { return i ? "Bricks" : "Snake"; }
static const char *const sizename[4] = { "80 x 25", "80 x 50", "100 x 25 wide", "100 x 50 wide" };
static const char *menuitem(int i) {
    static char b[40];
    switch (i) {
        case 0: return "Open a program       F2"; case 1: return "Sample papers";
        case 2: fmt(b, "Theme: %-13s F8", themes[cfg.theme].name); return b;
        case 3: fmt(b, "Size: %-14s F9", sizename[cfg.size]); return b;
        case 4: return cfg.sound ? "Sound: on" : "Sound: off"; case 5: return "Send window to a desktop"; case 6: return "Reset desktop";
        case 7: return "Help                 F1"; } return "Quit to DOS          Alt+X";
}
static const char *deskitem(int i) { static char b[16]; fmt(b, "Desktop %d%s", i + 1, i == ws ? " (here)" : ""); return b; }
static const char *algitem(int i) { static char b[16]; scpy(b, algname[i]); return b; }
static const char *keyitem(int i) { return keyname[i]; }
static const char *speeditem(int i) { return speedname[i]; }
static const char *pileitem(int i) { return pilename[i]; }
static u8 quit;
static const char *curpath(void) { struct win *w = fw(); return w && w->app == AP_FILES ? w->u.f.path : w && w->app == AP_SORT && !w->u.s.deck ? w->u.s.path : startdir; }
static void openhelp(void) { int i; for (i = 0; i < MAXW; i++) if (wins[i].used && wins[i].app == AP_HELP) { gows(wins[i].ws); setfocus(i); return; } attach(AP_HELP); }
static void openprompt(const char *path) {                     /* on a desktop of its own, if one is empty */
    int n, was = ws; struct win *w;
    for (n = 0; n < NWS && root[n] >= 0; n++);
    if (n < NWS && root[ws] >= 0) gows(n);
    if (!(w = attach(AP_TERM))) return;
    scpy(w->u.t.path, path); if (topen(w) && ws != was) { w->u.t.from = was + 1; say("The DOS prompt is on desktop %d. Alt+%d goes back.", ws + 1, was + 1); }
}
static void openmenu(void) {
    int r = 0, g; struct win *w; char p[68]; scpy(p, curpath());
again:
    r = pick("Open", openitem, 10, r);
    switch (r) {
        case 0: openfiles(p); break;  case 1: opensort(p, 0); break;  case 2: openrace(); break;  case 3: openedit(0); break;
        case 4: opennight(0); break;  case 5: attach(AP_CLOCK); break;  case 6: if ((w = attach(AP_FLIES))) flyinit(w); break;
        case 7: g = pick("Games", gameitem, 2, 0); if (g < 0) goto again;          /* Esc goes back a menu */
            if ((w = attach(g ? AP_BRICKS : AP_SNAKE))) { if (g) brnew(w); else snakenew(w); } break;  case 8: openhelp(); break;  case 9: openprompt(p); break;
    }
}
static void theme(void) { cfg.theme = (cfg.theme + 1) % NTHEME; setpalette(); say("Theme: %s", themes[cfg.theme].name); }
static void rows(void) { cfg.size = (cfg.size + 1) & 3; videoinit(); mouseinit(); relayout(); say("Size: %s", sizename[cfg.size]); }
static void tryquit(void) {
    int n = unsaved();
    if (n) fmt(dtext, "%d page%s unsaved changes that will be lost.\nQuit anyway?", n, n == 1 ? " has" : "s have"); else scpy(dtext, "Blow out the lantern and go back to DOS?");
    if (confirm("Quit", "&Quit")) quit = 1;
}
static void setmode(int m) { if (!fw()) return; if (full[ws]) { full[ws] = 0; relayout(); } mode = mode == m ? 0 : m; alldirty = 1; }
static void togglefull(void) { if (fw()) { full[ws] = !full[ws]; mode = 0; relayout(); } }
static void resetdesk(void);
static void mainmenu(void) {
    int r = pick("LANTERN", menuitem, 9, 0);
    switch (r) {
        case 0: openmenu(); break; case 1: samples(); break; case 2: theme(); break; case 3: rows(); break;
        case 4: cfg.sound = !cfg.sound; if (!cfg.sound) sndoff(); else snd(440, 6); break;
        case 5: if (fw()) { r = pick("Send window to", deskitem, NWS, ws); if (r >= 0) sendto(r); } break;
        case 6: resetdesk(); break; case 7: openhelp(); break; case 8: tryquit(); break;
    }
}
static void fkey(int i) {
    switch (i) {
        case 0: openhelp(); break; case 1: openmenu(); break; case 2: togglefull(); break; case 3: closewin(fw()); break;
        case 4: setmode(1); break; case 5: cycle(1); break; case 6: setmode(2); break; case 7: theme(); break; case 8: rows(); break; case 9: mainmenu(); break;
    }
}

/* ---- the programs, as the desktop sees them ---- */
static void app_title(struct win *w, char *t) {
    switch (w->app) {
        case AP_FILES: scpy(t, w->u.f.path); break;
        case AP_SORT: if (w->u.s.deck) fmt(t, "%s sort", algname[w->u.s.alg]); else fmt(t, "Sorter: %s", w->u.s.path); break;
        case AP_EDIT: case AP_NIGHT: fmt(t, "%s%s", w->u.e.dirty ? "* " : "", w->u.e.path[0] ? w->u.e.path : w->app == AP_EDIT ? "New note" : "Nightjar"); break;
        case AP_TERM: fmt(t, "DOS: %s", w->u.t.path); break; default: scpy(t, appname[w->app]);
    }
}
static void app_draw(struct win *w) {
    switch (w->app) { case AP_FILES: filesdraw(w); break; case AP_SORT: sortdraw(w); break; case AP_EDIT: editdraw(w); break; case AP_NIGHT: ndraw(w); break; case AP_TERM: tdraw(w); break;
        case AP_CLOCK: clockdraw(w); break; case AP_FLIES: flydraw(w); break; case AP_SNAKE: snakedraw(w); break; case AP_BRICKS: brdraw(w); break; case AP_HELP: helpdraw(w); break; }
}
static void app_tick(struct win *w) {
    switch (w->app) { case AP_SORT: sorttick(w); break; case AP_FLIES: if (visible(w)) flytick(w); break; case AP_SNAKE: if (visible(w)) snaketick(w); break; case AP_BRICKS: if (visible(w)) brtick(w); break;
        case AP_NIGHT: ntick(w); break; case AP_CLOCK: if (!(frameno & 15)) w->dirty = 1; break; }
}
static void app_btn(struct win *w, int id) {
    struct sorter *s = &w->u.s; int r; w->dirty = 1;
    if (w->app == AP_FILES) filesbtn(w, id);
    else if (w->app == AP_EDIT) { if (id == B_BACK) closewin(w); else { edsave(w, id == B_SAVEAS); w->zone = 0; } }
    else if (w->app == AP_NIGHT) { w->zone = 0; nmenu(w, id); }
    else if (w->app == AP_FLIES) flyinit(w);
    else if (w->app == AP_HELP) { if (id == B_RACE) openrace(); else samples(); }
    else if (w->app == AP_SORT) switch (id) {
        case B_SORT: sortgo(w); break;
        case B_RACE: racego(); break;
        case B_SPEED: r = pick("Speed", speeditem, 4, s->speed); if (r >= 0) s->speed = r; break;
        case B_KEY: r = pick("Sort by", keyitem, NKEY, s->key); if (r >= 0) { costop(w); s->state = 0; s->h1 = s->h2 = 255; s->key = r; mkkeys(w); ranks(w); s->sorted = 0; } break;
        case B_HOW: r = pick("Method", algitem, NALG, s->alg); if (r >= 0) { costop(w); s->state = 0; s->h1 = s->h2 = 255; s->alg = r; w->zone = 0; } break;
        case B_PILES: pilesgo(w); break;
        case B_BY: r = pick("Piles by", pileitem, 3, s->by); if (r >= 0) { s->by = r; pilesgo(w); } break;
        case B_BACK: costop(w); s->view = 0; s->state = 0; s->sel = s->top = 0; w->zone = 0; break;
        case B_FILE: filethem(w); break; case B_WHY: why(w); break; case B_UNDO: undo(w); break; case B_LIST: savelist(w); break;
    }
    alldirty = 1;
}
static void sortopen(struct win *w) {
    struct sorter *s = &w->u.s; struct frec r; char p[90]; u8 a, b; if (s->deck || s->co || !s->n) return;
    if (s->view) { if (!s->rows) return; getrow(w, s->sel, &a, &b); if (a == 255) return; getrec(w, b, &r); } else getrec(w, s->ord[s->sel], &r);
    fmt(p, "%s%s", s->path, r.name); openwith(p);
}
static int app_key(struct win *w, int k) {
    int r = 0, pg = w->h - 6; w->dirty = 1;
    switch (w->app) {
        case AP_FILES:
            if (k == K_ENTER) { filesopen(w); return 1; }
            if (k == K_DEL) { filesbtn(w, B_DEL); return 1; }
            if (k == K_BS && w->u.f.n && slen(w->u.f.path) > 3) { w->u.f.sel = 0; filesopen(w); return 1; }
            return listkey(k, &w->u.f.sel, w->u.f.n, pg);
        case AP_SORT:
            if (w->u.s.deck || w->u.s.co) return 0;
            if (k == K_ENTER) { sortopen(w); return 1; }
            return listkey(k, &w->u.s.sel, w->u.s.view ? w->u.s.rows : w->u.s.n, pg);
        case AP_EDIT: return editkey(w, k); case AP_NIGHT: return nkey(w, k); case AP_TERM: return tkey(w, k);
        case AP_SNAKE: { struct snake *s = &w->u.sn; static const u16 ks[4] = { K_LT, K_RT, K_UP, K_DN };
            if (s->dead == 1) { if (k == K_ENTER || k == ' ') { snakenew(w); return 1; } return 0; }
            for (r = 0; r < 4; r++) if (k == ks[r]) { if ((r ^ s->dir) != 1) { s->ndir = r; s->dead = 0; } return 1; }
            return 0; }
        case AP_BRICKS: if (k == ' ' || k == K_ENTER || k == K_UP) { brgo(w); return 1; } return k == K_LT || k == K_RT || k == K_DN;
        case AP_HELP: { u16 t = w->u.h.top; int max = helprows - (w->h - 3); if (max < 0) max = 0; r = listkey(k, &t, max + 1, pg); w->u.h.top = t; return r; }
    }
    return 0;
}

/* ---- input ---- */
static void key(int k) {
    struct win *w = fw(); int i, d = -1;
    if (k >= K_F1 && k < K_F1 + 10) { fkey(k - K_F1); return; }
    switch (k) { case K_ALT: d = 0; break; case K_ART: d = 1; break; case K_AUP: d = 2; break; case K_ADN: d = 3; break; }
    if (d >= 0) { if (shifted()) swapwin(d); else movefocus(d); return; }
    if (k >= K_A1 && k < K_A1 + NWS) { if (shifted()) sendto(k - K_A1); else gows(k - K_A1); return; }
    if (mode) {
        switch (k) { case K_LT: d = 0; break; case K_RT: d = 1; break; case K_UP: d = 2; break; case K_DN: d = 3; break; }
        if (d >= 0) { if (mode == 1) resize(d); else swapwin(d); return; }
        if (k == K_ENTER || k == K_ESC) { mode = 0; alldirty = 1; return; }
    }
    if (k == ALT('D') || k == ALT('N')) { openmenu(); return; }
    if (k == ALT('F')) { togglefull(); return; }
    if (k == ALT('Q') || k == ALT('W')) { closewin(w); return; }
    if (k == ALT('R')) { setmode(1); return; }
    if (k == ALT('M')) { setmode(2); return; }
    if (k == ALT('X')) { tryquit(); return; }
    if (k == ALT('H')) { splitnext = 1; say("The next window opens beside this one."); return; }
    if (k == ALT('V')) { splitnext = 2; say("The next window opens below this one."); return; }
    if (k == ALT('S') && w) { i = nodes[leafof(focus[ws])].par; if (i >= 0) nodes[i].dir ^= 1; relayout(); return; }
    if (!w) { if (k == K_ENTER) openmenu(); else if (k == K_ESC) mainmenu(); return; }
    w->dirty = 1;
    if (k == K_TAB || k == K_STAB) {
        if (w->app == AP_TERM) app_key(w, k);
        if (!w->nb) return;
        if (!w->zone) w->zone = 1, w->bsel = k == K_TAB ? 0 : w->nb - 1; else w->zone = 0;
        return;
    }
    if (w->zone) {
        if (k == K_LT) { w->bsel = w->bsel ? w->bsel - 1 : w->nb - 1; return; }
        if (k == K_RT) { w->bsel = (w->bsel + 1) % w->nb; return; }
        if (k == K_ENTER || k == ' ' || (k == K_DN && w->app == AP_NIGHT)) { app_btn(w, w->b[w->bsel].id); return; }
        if (k == K_DN || k == K_ESC) { w->zone = 0; return; }
        if (k == K_UP) return;
        if (w->app == AP_NIGHT && k < 256) for (i = 0; i < w->nb; i++) if (up(k) == w->b[i].hot) { app_btn(w, w->b[i].id); return; }
        if (istext(w)) w->zone = 0;
    }
    if (app_key(w, k)) return;
    if (k == K_ESC) { mainmenu(); return; }
    if (k == K_UP && w->nb) { w->zone = 1; return; }
    if (k == ' ' && w->nb) k = w->b[0].hot;
    if (k < 256 && !istext(w)) for (i = 0; i < w->nb; i++) if (w->b[i].hot && up(k) == w->b[i].hot) { app_btn(w, w->b[i].id); return; }
}
static s8 drag = -1, textdrag = -1;              /* the divider, or the Nightjar window, being dragged */
static void click(void) {
    int i, x, y, r; struct win *w;
    if (!my) {
        if (mx < 11) { mainmenu(); return; }
        for (i = 0; i < NWS; i++) if (mx >= wsx[i] && mx < wsx[i] + 3) gows(i);
        return;
    }
    if (my == SH - 1) { for (i = 0; i < 10; i++) if (mx >= fkx[i] && mx < fkx[i + 1] - 1) { toastt = 0; alldirty = 1; fkey(i); return; } return; }
    if (root[ws] < 0) { openmenu(); return; }
    for (i = 0; i < MAXW; i++) {
        w = &wins[i]; if (!visible(w) || mx < w->x || my < w->y || mx >= w->x + w->w || my >= w->y + w->h) continue;
        if (my == w->y && mx >= w->x + w->w - 4 && mx < w->x + w->w - 1) { setfocus(i); closewin(w); return; }
        x = mx - w->x - 1; y = my - w->y - 1;
        for (r = 0; r < MAXW * 2 && !full[ws]; r++) {          /* on the line between two windows? */
            struct node *n = &nodes[r], *b; int c = r; if (!n->used || n->win >= 0) continue;
            while (nodes[c].par >= 0) c = nodes[c].par;
            if (c != root[ws]) continue;
            b = &nodes[(int)n->b];
            if (!n->dir ? (mx == b->x || mx == b->x - 1) && my > n->y && my < n->y + n->h - 1 : my == b->y - 1 && mx >= n->x && mx < n->x + n->w) { drag = r; }
        }
        if (focus[ws] != i) setfocus(i);
        w->dirty = 1; if (drag >= 0) return;
        for (r = 0; r < w->nb; r++) if (y == w->b[r].y && x >= w->b[r].x && x < w->b[r].x + w->b[r].w) { app_btn(w, w->b[r].id); return; }
        if (w->app == AP_NIGHT) { w->zone = 0; if (y >= w->btop) { textdrag = i; nmouse(w, x, y, 0); } return; }
        w->zone = 0; y -= w->btop; if (y < 0 || x < 0) return;
        if (w->app == AP_FILES && w->u.f.top + y < w->u.f.n) { w->u.f.sel = w->u.f.top + y; if (mdouble) filesopen(w); }
        if (w->app == AP_SORT && !w->u.s.deck && !w->u.s.co && y < w->h - 4 - w->btop && w->u.s.top + y < (w->u.s.view ? w->u.s.rows : w->u.s.n)) { w->u.s.sel = w->u.s.top + y; if (mdouble) sortopen(w); }
        if (w->app == AP_BRICKS) brgo(w);
        if (w->app == AP_SNAKE && w->u.sn.dead == 1) snakenew(w);
        if (w->app == AP_EDIT) {
            struct edit *e = &w->u.e; long o = e->top, n = 0; setfs(w->seg);
            while (y-- > 0 && (n = nextrow(e, o, ewid(w))) >= 0) o = n;
            n = nextrow(e, o, ewid(w)); r = (n < 0 ? e->len : n - 1) - o; x--; if (x < 0) x = 0; e->cur = o + (x < r ? x : r); e->want = 0;
        }
        return;
    }
}
static void dodrag(void) {
    struct node *n = &nodes[drag]; int r; if (mrel || !mdown || !n->used) { drag = -1; return; }
    r = n->dir ? (my + 1 - n->y) * 100 / n->h : (mx - n->x) * 100 / n->w;
    if (r < 10) r = 10;
    if (r > 90) r = 90;
    if (r != n->ratio) { n->ratio = r; relayout(); }
}

/* ---- start and finish ---- */
/* The desktop is kept in LANTERN.DSK as plain text: each desktop's splits and
   windows, outermost first.  Programs go by name, so the file still makes sense
   to later versions, and anything unreadable is simply left out. */
static char deskname[84], desktmp[84]; static u32 deskwas;
static u32 hashof(u32 h, const void *p, int n) { const u8 *q = p; while (n--) h = (h ^ *q++) * 16777619u; return h; }
static u32 deskhash(void) {
    u32 h = 2166136261u; int i; const struct win *w;
    h = hashof(h, root, NWS); h = hashof(h, focus, NWS); h = hashof(h, full, NWS); h = hashof(h, &ws, 1);
    for (i = 0; i < MAXW * 2; i++) if (nodes[i].used) h = hashof(h, &nodes[i], 7);
    for (i = 0; i < MAXW; i++) if ((w = &wins[i])->used) {
        h = hashof(h, &w->app, 1); if (w->app == AP_FILES || w->app == AP_TERM || istext(w)) h = hashof(h, w->u.f.path, slen(w->u.f.path));
        if (w->app == AP_SORT) h = hashof(h, w->u.s.path, slen(w->u.s.path)), h = hashof(h, &w->u.s.deck, 4), h = hashof(h, &w->u.s.by, 1); }
    return h;
}
static void putnode(int h, int n) {
    char l[140]; struct node *q = &nodes[n]; struct win *w; struct sorter *s;
    if (q->win < 0) { fmt(l, "split %s %d\r\n", q->dir ? "below" : "beside", q->ratio); fwrite_(h, l, slen(l)); putnode(h, q->a); putnode(h, q->b); return; }
    w = &wins[(int)q->win]; s = &w->u.s; fmt(l, "window %s %s", appname[w->app], focus[w->ws] == q->win ? "*" : "-");
    if (w->app == AP_SORT) fmt(l + slen(l), " %d %d %d %d %d", s->deck, s->key, s->alg, s->speed, s->by);
    if (w->app == AP_FILES || w->app == AP_SORT || w->app == AP_TERM || istext(w)) { scat(l, " "); scat(l, w->u.f.path); }
    scat(l, "\r\n"); fwrite_(h, l, slen(l));
}
static void savedesk(void) {
    u32 k = deskhash(); int h, i, ok; char l[40]; if (k == deskwas) return;
    deskwas = k; if ((h = fcreate(desktmp)) < 0) return;
    fmt(l, "LANTERN 1\r\nat %d\r\n", ws + 1); fwrite_(h, l, slen(l));
    for (i = 0; i < NWS; i++) if (root[i] >= 0) { fmt(l, "desktop %d%s\r\n", i + 1, full[i] ? " full" : ""); fwrite_(h, l, slen(l)); putnode(h, root[i]); }
    ok = fwrite_(h, "end\r\n", 5) == 5; fclose_(h);
    if (ok) { fdelete(deskname); frename(desktmp, deskname); }         /* swap only once the new one is complete */
}
static int rdh, rdn, rdi; static char rdl[140], *rdp;
static int rdline(void) {
    int n = 0; char c;
    for (;;) {
        if (rdi >= rdn) { rdn = fread_(rdh, tbuf, 512); rdi = 0; if (rdn <= 0) { rdn = 0; if (!n) return 0; break; } }
        c = tbuf[rdi++]; if (c == '\n') break;
        if (c != '\r' && n < 138) rdl[n++] = c;
    }
    rdl[n] = 0; rdp = rdl; return 1;
}
static char *word(void) { char *p; while (*rdp == ' ') rdp++; p = rdp; while (*rdp && *rdp != ' ') rdp++; if (*rdp) *rdp++ = 0; return p; }
static int number(int lo, int hi, int def) { const char *p = word(); int v = 0; if (!*p) return def; while (*p >= '0' && *p <= '9' && v < 9999) v = v * 10 + *p++ - '0'; return *p || v < lo || v > hi ? def : v; }
static int isdir(const char *p) {
    char d[70]; int l = slen(p);
    if (l < 3 || l > 66 || p[1] != ':' || p[l - 1] != '\\') return 0;
    if (l == 3) { R.dx = up(p[0]) - 'A' + 1; dos(0x3600); return (u16)R.ax != 0xFFFF; }
    scpy(d, p); d[l - 1] = 0; return exists(d) && dta[21] & 16;
}
static int getnode(int d, int depth) {        /* one split or window; -1 if it can't be brought back */
    int n, a, b, i, k, star; struct win *w; char *p; if (!rdline() || depth > MAXW) return -1;
    p = word();
    if (!icmp(p, "split")) {
        k = !icmp(word(), "below"); i = number(5, 95, 50); a = getnode(d, depth + 1); b = getnode(d, depth + 1);
        if (a < 0 || b < 0) return a < 0 ? b : a;
        if ((n = newnode()) < 0) return a;
        nodes[n].dir = k; nodes[n].ratio = i; nodes[n].a = a; nodes[n].b = b; nodes[a].par = nodes[b].par = n; return n;
    }
    if (icmp(p, "window")) return -1;
    p = word(); for (k = 0; k < NAPP && icmp(p, appname[k]); k++);
    for (i = 0; i < MAXW && wins[i].used; i++);
    if (k == NAPP || i == MAXW) return -1;
    star = *word() == '*'; w = &wins[i]; memset(w, 0, sizeof *w); w->app = k; w->ws = d;
    if (k == AP_SORT) { struct sorter *s = &w->u.s; s->deck = number(0, 1, 0); s->key = number(0, NKEY - 1, 0); s->alg = number(0, NALG - 1, AL_QUICK); s->speed = number(0, 3, 1); s->by = number(0, 2, 0); }
    if (k == AP_FILES || k == AP_SORT || k == AP_TERM) { p = word(); scpy(w->u.f.path, isdir(p) ? p : startdir); }
    if (istext(w)) { p = word(); if (*p) { if (slen(p) > 80 || !exists(p)) return -1; scpy(w->u.e.path, p); } }
    if ((n = newnode()) < 0) return -1;
    w->used = 1; nodes[n].win = i; if (star) focus[d] = i; return n;
}
static int loaddesk(void) {
    int i, d, at = 0; struct win *w; char *p;
    if ((rdh = fopen_(deskname)) < 0 && (rdh = fopen_(desktmp)) < 0) return 0;
    rdn = rdi = 0; if (!rdline() || icmp(word(), "LANTERN")) { fclose_(rdh); return 0; }
    while (rdline()) {
        p = word(); if (!icmp(p, "at")) at = number(1, NWS, 1) - 1;
        if (!icmp(p, "desktop")) {
            d = number(1, NWS, 0) - 1; if (d < 0 || root[d] >= 0) continue;
            i = !icmp(word(), "full"); root[d] = getnode(d, 0);
            if (root[d] >= 0) { if (focus[d] < 0) focus[d] = firstleaf(root[d]); full[d] = i; }
        }
    }
    fclose_(rdh); ws = at; relayout();
    for (i = 0; i < MAXW; i++) if ((w = &wins[i])->used) switch (w->app) {       /* now that they have a size, start them */
        case AP_FILES: if ((w->seg = dalloc(FILEPARAS))) filesload(w); else detach(w); break;
        case AP_SORT: if ((w->seg = dalloc(SORTPARAS))) sortload(w); else detach(w); break;
        case AP_EDIT: editin(w, w->u.e.path[0] ? w->u.e.path : 0); break; case AP_NIGHT: nopen(w, w->u.e.path[0] ? w->u.e.path : 0); break;
        case AP_FLIES: flyinit(w); break; case AP_SNAKE: snakenew(w); break; case AP_BRICKS: brnew(w); break; case AP_TERM: topen(w); break;
    }
    return 1;
}
static void firstdesk(void) {
    struct win *q, *h; ws = 0; openfiles(startdir); h = attach(AP_HELP); splitnext = 2; q = attach(AP_FLIES); if (q) flyinit(q); setfocus(widx(h));
}
static void resetdesk(void) {
    int i, n = unsaved(); struct win *w;
    scpy(dtext, "Close every window and go back to how\nLantern looked the first time?"); if (n) scat(dtext, "\n\nUnsaved notes will be lost.");
    if (!confirm("Reset desktop", "&Reset")) return;
    for (i = 0; i < MAXW; i++) if ((w = &wins[i])->used) { if (istext(w)) w->u.e.dirty = 0; closewin(w); }
    firstdesk();
}

/* Theme, size, sound and best scores are written soon after they change, so
   closing the DOSBox window loses nothing. */
static char cfgname[84]; static u8 was[sizeof cfg];
static void savecfg(void) {
    int i, h; for (i = 0; i < sizeof cfg && was[i] == ((u8 *)&cfg)[i]; i++);
    if (i == sizeof cfg) return;
    memcpy(was, &cfg, sizeof cfg); if ((h = fcreate(cfgname)) >= 0) { fwrite_(h, &cfg, sizeof cfg); fclose_(h); }
}
static void findcomspec(void) {
    u16 env = peekw(psp, 0x2C); int o = 0, i; char b[8];
    while (peekb(env, o)) {
        for (i = 0; i < 8; i++) b[i] = peekb(env, o + i);
        if (b[0] == 'C' && b[1] == 'O' && b[2] == 'M' && b[3] == 'S' && b[7] == '=') { for (i = 0; i < 66 && (comspec[i] = peekb(env, o + 8 + i)); i++); return; }
        while (peekb(env, o)) o++;
        o++;
    }
}
__attribute__((used)) void cmain(void) {
    char home[68]; int h, i, k; u8 rd[sizeof cfg]; static u32 back[64]; extern u8 _mainparas[];
    farsp = back; asm("movw %%cs,%0" : "=r"(mainseg)); nightseg = mainseg + (u16)(u32)_mainparas;
    cfg.magic = 0xF1; cfg.sound = 1; SH = 25; SW = 80;
    u8 arg[128]; for (i = 0; i < 128; i++) arg[i] = peekb(psp, 0x80 + i);
    char argb[68];
    for (i = 0, k = 1; k <= arg[0] && arg[k] == ' '; k++);
    while (k <= arg[0] && arg[k] > ' ' && i < 66) argb[i++] = arg[k++];
    argb[i] = 0;
    bbseg = dalloc(100 * 50 * 2 / 16); 
    if (!bbseg || memfree() < 48) { R.dx = (u32)"LANTERN needs about 160 KB of free memory.\r\n$"; dos(0x0900); return; }
    setgs(bbseg); vectors(); findcomspec(); getcwd_(home); scpy(startdir, home);
    if (argb[0]) {
        i = slen(argb); if (i > 1 && argb[1] == ':') { R.dx = up(argb[0]) - 'A'; dos(0x0E00); }
        if (i > 3 && argb[i - 1] == '\\') argb[i - 1] = 0;
        R.dx = (u32)argb; if (i != 2 || argb[1] != ':') dos(0x3B00);
        getcwd_(startdir); setcwd(home);
    }
    scpy(homedir, home); fmt(cfgname, "%sLANTERN.CFG", home); fmt(deskname, "%sLANTERN.DSK", home); fmt(desktmp, "%sLANTERN.DS$", home);
    if ((h = fopen_(cfgname)) >= 0) { memset(rd, 0, sizeof rd); if (fread_(h, rd, sizeof rd) >= 4 && rd[0] == 0xF1 && rd[1] < NTHEME && rd[3] < 4) memcpy(&cfg, rd, sizeof cfg); fclose_(h); }
    memcpy(was, &cfg, sizeof cfg);
    rng = ticks() * 40503UL + 77;
    for (i = 0; i < NWS; i++) root[i] = focus[i] = -1;
    hook9(1); getcwd_(home); rescan(startdir); setcwd(home); sndinit(); videoinit(); mouseinit(); setcwd(startdir);
    if (!loaddesk()) firstdesk();
    else if (argb[0]) { for (i = 0; i < MAXW && !(wins[i].used && wins[i].app == AP_FILES && !icmp(wins[i].u.f.path, startdir)); i++); if (i == MAXW) openfiles(startdir); else { ws = wins[i].ws; setfocus(i); } }
    toastt = 0; alldirty = 1;
    while (!quit) {
        k = pump(); if (!(frameno & 63) && drag < 0) savecfg(), savedesk();
        if (textdrag >= 0) { if (mrel || !mdown || !wins[textdrag].used) textdrag = -1; else nmouse(&wins[textdrag], mx - wins[textdrag].x - 1, my - wins[textdrag].y - 1, 1); }
        if (drag >= 0) dodrag(); else if (mhit) click();
        if (k) { mshow = 0; if (toastt) toastt = 1; key(k); }
    }
    hook9(0); sndoff(); bios(0x10, 3); for (i = 0; i < MAXW; i++) if (wins[i].used && wins[i].app == AP_SORT) costop(&wins[i]);
    savecfg(); savedesk();
    setcwd(home); R.dx = (u32)"The lantern is out. Good night.\r\n$"; dos(0x0900);
}
