/* ---------------------------------------------------------------------------
   term.h - a DOS prompt in a window  (part of night.c's code segment)

   DOS has one screen and one program at a time, so this takes some care:

   - A command runs through COMMAND.COM with its output going to a file, which
     is then shown here.  Lantern stays on the screen the whole time.
   - While it runs we listen in on two BIOS services.  When the program waits
     for a key (INT 16h), we first show what it has said so far, so questions
     like "Are you sure (Y/N)?" work.  When it starts to paint the screen for
     itself (INT 10h), it's a full-screen program: we step aside, and the
     desktop comes back when it ends.
   ------------------------------------------------------------------------ */
#define TCAP 16000u                      /* letters of scrollback */
static struct win *TW; static struct shell *t; static int tout; static u32 tpos;
static u8 taken, tnew; static u16 tlast, tline, tcol;

asm(".section .text.hooks,\"ax\"\n.code16\n"
    ".globl hook10\nhook10: cmpb $1,%cs:tcap\n je 1f\n ljmpw *%cs:told10\n"
    "1: pushal\n movl $tvideo,%ebx\n jmp 2f\n"
    ".globl hook16\nhook16: cmpb $1,%cs:tcap\n je 1f\n ljmpw *%cs:told16\n"
    "1: pushal\n movl $tkeys,%ebx\n"
    /* onto a stack of our own, where C code can run */
    "2: pushw %ds\n pushw %es\n pushw %fs\n pushw %gs\n movb $2,%cs:tcap\n"
    " movw %sp,%bp\n movzwl 42(%bp),%ecx\n movw %cs:tds,%dx\n movw %dx,%ds\n movw %dx,%es\n"
    " movl %esp,tsp\n movw %ss,tsp+4\n movw %dx,%ss\n movl $tstack+4096,%esp\n cld\n sti\n"
    " pushl %ecx\n movzwl %ax,%eax\n pushl %eax\n calll *%ebx\n cli\n"
    " movb $1,%cs:tcap\n cmpb $2,%al\n jne 3f\n movb $0,%cs:tcap\n3: movb %al,%cs:tres\n cmpl $tkeys,%ebx\n movb $0,%cs:twho\n jne 4f\n movb $1,%cs:twho\n"
    "4: lssl tsp,%esp\n popw %gs\n popw %fs\n popw %es\n popw %ds\n popal\n"
    " cmpb $1,%cs:tres\n je 5f\n cmpb $0,%cs:twho\n jne 6f\n ljmpw *%cs:told10\n6: ljmpw *%cs:told16\n5: iretw\n"
    "tcap: .byte 0\ntres: .byte 0\ntwho: .byte 0\n.balign 2\ntds: .word 0\ntold10: .long 0\ntold16: .long 0\n.text\n.code16gcc\n");
extern void hook10(void), hook16(void);
u32 tsp[2]; u8 tstack[4096];

/* ---- the text ---- */
static void tclear(void) { t->len = tline = tcol = 0; }
static void tput(u8 c) {
    static u8 esc; static const char own[] = "$$$"; u32 i; int j;
    if (esc) {                                                   /* ANSI codes: only "clear the screen" means anything here */
        if (esc == 1) { esc = c == '[' ? 2 : 0; return; }
        if (c >= '@') { if (c == 'J') tclear(); esc = 0; }
        return;
    }
    if (c == 27) { esc = 1; return; }
    if (c == 8) { if (t->len > tline) t->len--, tcol -= tcol > 0; return; }
    if (c == 9) { do tput(' '); while (tcol & 7); return; }
    if (c == 13 || c == 7 || c == 26 || !c) return;
    if (c == 12) { tclear(); return; }
    if (c == 1) c = ' ';                                         /* 1 marks the lines you typed */
    if (t->len >= TCAP - 1) {                                    /* full: forget the oldest quarter */
        for (i = TCAP / 4; i < t->len && at(i) != '\n'; i++);
        if (i < t->len) i++;
        if (i > tline) i = tline ? tline : TCAP / 4;
        fmove(0, i, t->len - i); t->len -= i; tline = tline > i ? tline - i : 0;
    }
    if (c == '\n') {                                             /* keep our own scratch file out of DIR */
        for (i = tline; i + 3 <= t->len; i++) { for (j = 0; j < 3 && at(i + j) == own[j]; j++); if (j == 3 && at(tline) == 'L' && at(tline + 1) == 'A') { t->len = tline; tcol = 0; return; } }
    }
    *(FS u8 *)(u32)t->len++ = c; tcol++; if (c == '\n') tline = t->len, tcol = 0;
}
static void tputs(const char *s) { while (*s) tput(*s++); }
static void techo(const char *s) { *(FS u8 *)(u32)t->len++ = 1; tcol++; tputs(s); }
static void seek(int how, u32 o) { R.bx = tout; R.cx = o >> 16; R.dx = o & 0xFFFF; dos(0x4200 | how); }
static void feed(void) {                                         /* read what the program has written since last time */
    int i, n; seek(0, tpos);
    while ((n = fread_(tout, buf, 512)) > 0) { setfs(TW->seg); for (i = 0; i < n; i++) tput(buf[i]); tpos += n; tnew = 1; }
    seek(2, 0);
}

/* ---- called from the two hooks, in the middle of someone else's program ----
   Return 0 to pass the call on, 1 if it has been dealt with, 2 to step aside. */
__attribute__((used)) int tkeys(u32 ax, u32 cs) {
    int ah = ax >> 8; if (ah == 1 || ah == 0x11) { if ((u16)(ticks() - tlast) < 3) return 0; } else if (ah && ah != 0x10) return 0;
    else if (peekw(0x40, 0x1A) != peekw(0x40, 0x1C)) return 0;   /* it has a key already */
    tlast = ticks(); xguard(0); feed(); if (tnew) { tnew = 0; xframe(TW); } xguard(1); return 0;
}
__attribute__((used)) int tvideo(u32 ax, u32 cs) {
    int ah = ax >> 8, al = ax & 255, h; static u8 b;
    if (ah == 0x0E) { b = al; xguard(0); seek(2, 0); fwrite_(tout, &b, 1); xguard(1); return 1; }         /* printing through the BIOS */
    if (cs >= 0xF000) {                                          /* DOSBox's own commands */
        if (!ah) { xguard(0); feed(); setfs(TW->seg); tclear(); tnew = 1; xguard(1); return 1; }          /* CLS */
        return ah == 1 || ah == 2 || ah == 9 || ah == 10;
    }
    if (ah == 3 || ah == 8 || ah == 0x0D || ah == 0x0F || ah == 0x12 || ah == 0x14 || (ah == 0x10 && (al == 7 || al == 8 || al == 9 || al >= 0x15)) || (ah == 0x11 && al == 0x30)
        || (ah >= 0x1A && ax != 0x4F02)) return 0;               /* only asking */
    xguard(0); feed(); taken = 1;
    asm volatile("movb $0,%%cs:tcap" : : : "memory"); bios(0x10, 3);
    if ((h = openat("CON", 1)) >= 0) { R.bx = h; R.cx = 1; dos(0x4600); R.bx = h; R.cx = 2; dos(0x4600); fclose_(h); }
    xguard(1); return 2;
}

/* ---- running a command ---- */
static u16 oldv[4];
static void hook(int n, int i, void (*f)(void)) { R.es = R.ds = myseg(); R.ax = 0x3500 | n; intr(0x21, &R); oldv[i] = R.bx; oldv[i + 1] = R.es; R.ax = 0x2500 | n; R.dx = (u32)f; R.ds = R.es = nightseg; intr(0x21, &R); R.es = 0; }
static void unhook(int n, int i) { R.ax = 0x2500 | n; R.dx = oldv[i]; R.ds = R.es = oldv[i + 1]; intr(0x21, &R); R.es = 0; }
static void scrape(void) {                                       /* a full-screen program's parting words */
    int r, c, n, rows = peekb(0x40, 0x50 + 1), w = peekw(0x40, 0x4A); u8 m = peekb(0x40, 0x49), k;
    if (m > 3 || w > 132 || rows > 49) return;
    if (peekb(0x40, 0x50)) rows++;
    for (r = 0; r < rows; r++) { for (n = w; n && peekb(0xB800, (r * w + n - 1) * 2) <= ' '; n--); for (c = 0; c < n; c++) { k = peekb(0xB800, (r * w + c) * 2); setfs(TW->seg); tput(k < ' ' ? ' ' : k); } setfs(TW->seg); tput('\n'); }
}
static void run(struct win *w, const char *cmd) {
    static u16 pb[7]; static u8 tail[128]; char f[84]; int e, s1, s2, l;
    if (!comspec[0]) { tputs("I can't find COMMAND.COM, so commands can't run.\n"); return; }
    fmt(f, "%sLANTERN.$$$", homedir); if ((tout = fcreate(f)) < 0) { tputs("This needs room for a small scratch file, and the disk is full or read-only.\n"); return; }
    TW = w; tpos = 0; taken = tnew = 0; tlast = ticks(); w->zone = 1; xframe(w);          /* zone: a command is running */
    R.bx = 1; s1 = dos(0x4500) ? -1 : (u16)R.ax; R.bx = 2; s2 = dos(0x4500) ? -1 : (u16)R.ax;
    R.bx = tout; R.cx = 1; dos(0x4600); R.bx = tout; R.cx = 2; dos(0x4600);
    fmt((char *)tail + 1, " /C %s", cmd); l = slen((char *)tail + 1); tail[0] = l; tail[l + 1] = 13;
    pb[0] = 0; pb[1] = (u32)tail; pb[2] = myseg(); pb[3] = pb[5] = 0x5C; pb[4] = pb[6] = psp;
    xchild(0, t->path); hook(0x10, 0, hook10); hook(0x16, 2, hook16);
    asm volatile("movw %%ds,%%cs:tds\n movl %0,%%cs:told10\n movl %1,%%cs:told16\n movb $1,%%cs:tcap" : : "r"(*(u32 *)oldv), "r"(*(u32 *)(oldv + 2)) : "memory");
    R.dx = (u32)comspec; R.bx = (u32)pb; e = dos(0x4B00);
    asm volatile("movb $0,%%cs:tcap" : : : "memory"); unhook(0x16, 2); unhook(0x10, 0);
    if (s1 >= 0) { R.bx = s1; R.cx = 1; dos(0x4600); fclose_(s1); }
    if (s2 >= 0) { R.bx = s2; R.cx = 2; dos(0x4600); fclose_(s2); }
    w->zone = 0; begin(w); t = &w->u.t; feed(); setfs(w->seg); if (taken) scrape();
    fclose_(tout); fdelete(f); xchild(taken ? 2 : 1, t->path);
    setfs(w->seg); if (t->len > tline) tput('\n');
    if (e) tputs("That wouldn't start. There may not be enough free memory: close a window first.\n");
    xrefresh(); setfs(w->seg);
}

/* ---- the window ---- */
static char hist[8][80]; static u8 nhist;
static void prompt(char *o) { int l; scpy(o, t->path); l = slen(o); if (l > 3 && o[l - 1] == '\\') o[l - 1] = 0; scat(o, ">"); }
static void tuse(struct win *w) { begin(w); t = &w->u.t; tline = t->len; while (tline && at(tline - 1) != '\n') tline--; tcol = t->len - tline; }
int topen(struct win *w) {
    memset(w->u.t.in, 0, 90); w->u.t.len = w->u.t.back = w->u.t.n = w->u.t.cur = 0; w->zone = 0; w->seg = dalloc(TCAP / 16 + 1);
    if (!w->seg) { xclose(w); xsay("Not enough memory for a DOS prompt. Close a window first."); return 0; }
    tuse(w); tputs("Type a DOS command and press Enter.\nHELP lists them. EXIT closes this.\n\n"); return 1;
}
static void enter(struct win *w) {
    char line[180], c[90], *p, *q; int i, l;
    for (p = t->in; *p == ' '; p++);
    scpy(c, p); for (l = slen(c); l && c[l - 1] == ' '; ) c[--l] = 0;
    prompt(line); scat(line, t->in); scat(line, "\n"); t->in[0] = 0; t->n = t->cur = t->back = 0; t->h = 0;
    techo(line); if (!c[0]) return;
    if (!nhist || icmp(hist[0], c)) { for (i = 7; i; i--) memcpy(hist[i], hist[i - 1], 80); scpy(hist[0], c); if (nhist < 8) nhist++; }
    for (q = c; *q && *q != ' '; q++);
    i = *q; *q = 0;
    if (!icmp(c, "EXIT")) { xclose(w); W = 0; return; }
    if (!icmp(c, "CLS")) { tclear(); return; }
    if (!icmp(c, "LANTERN") || !icmp(c, "LANTERN.EXE")) { tputs("You're already in it.\n"); return; }
    if (!i && (!icmp(c, "COMMAND") || !icmp(c, "COMMAND.COM"))) { xprompt(t->path); tuse(w); return; }
    if (!icmp(c, "NIGHTJAR")) {
        for (p = q + (i != 0); *p == ' '; p++);
        if (!*p) { xopen(0); W = 0; return; }
        if (p[1] == ':') scpy(line, p); else { scpy(line, t->path); if (*p == '\\') line[2] = 0; if (slen(line) + slen(p) > 80) return; scat(line, p); }
        if (exists(line)) { xopen(line); W = 0; } else tputs("There's no file by that name.\n");
        return;
    }
    *q = i; run(w, c); if (t->len && tcol == 0 && at(t->len - 1) == '\n' && t->len > 1 && at(t->len - 2) != '\n') tput('\n');
}
static void complete(void) {                                     /* Tab fills in a file name; Tab again tries the next one */
    static char stem[80]; static u8 nth, from; char p[170]; int i, ok, l; const char *nm = (char *)dta + 30;
    if (!t->tab) { for (i = t->cur; i && t->in[i - 1] != ' '; i--); from = i; t->in[t->cur] = 0; scpy(stem, t->in + i); nth = 0; }
    if (!stem[0] && !from) return;
    p[0] = 0; if (stem[1] != ':') { scpy(p, t->path); if (stem[0] == '\\') p[2] = 0; }
    scat(p, stem); for (l = slen(p), i = 0; l && p[l - 1] != '\\'; l--) if (p[l - 1] == '.') i = 1;
    scat(p, i ? "*" : "*.*");
    for (i = 0, ok = findfirst(p, 0x10); ok; ok = findnext()) if (nm[0] != '.' && !isub(nm, "$$$") && i++ == nth) break;
    if (!ok) { if (nth) { nth = 0; t->tab = 1; complete(); } return; }
    for (l = slen(stem); l && stem[l - 1] != '\\' && stem[l - 1] != ':'; l--);
    if (from + l + slen(nm) > 76) return;
    memcpy(t->in + from, stem, l); scpy(t->in + from + l, nm); t->n = t->cur = slen(t->in); nth++; t->tab = 1;
}
int tkey(struct win *w, int k) {
    int i, pg = w->h - 4; tuse(w); w->dirty = 1; if (k != K_TAB) t->tab = 0;
    if (k != K_PGUP && k != K_PGDN) t->back = 0;
    switch (k) {
        case K_ENTER: enter(w); return 1;
        case K_ESC: if (!t->n) return 0; t->in[0] = 0; t->n = t->cur = 0; break;
        case K_LT: if (t->cur) t->cur--; break; case K_RT: if (t->cur < t->n) t->cur++; break;
        case K_HOME: t->cur = 0; break; case K_END: t->cur = t->n; break;
        case K_UP: case K_DN:
            if (k == K_UP ? t->h < nhist : t->h > 0) { t->h += k == K_UP ? 1 : -1; if (t->h) scpy(t->in, hist[t->h - 1]); else t->in[0] = 0; t->n = t->cur = slen(t->in); } break;
        case K_PGUP: t->back += pg > 1 ? pg : 1; break; case K_PGDN: t->back -= t->back < pg ? t->back : pg; break;
        case K_TAB: complete(); break;
        case K_BS: if (!t->cur) break; t->cur--; /* fall through */
        case K_DEL: if (t->cur < t->n) { for (i = t->cur; i < t->n; i++) t->in[i] = t->in[i + 1]; t->n--; } break;
        default: if (k < 32 || k > 255 || t->n >= 76) return k < 256; for (i = ++t->n; i > t->cur; i--) t->in[i] = t->in[i - 1]; t->in[t->cur++] = k;
    }
    return 1;
}
void tdraw(struct win *w) {
    struct win *was = W; struct shell *ot = t; char p[180]; int x, y, l, pl, n, a, foc, live = w->zone; long need, have; u32 o, z;
    begin(w); t = &w->u.t; w->nb = 0; w->btop = 0; foc = xfocused(w); fill(0, 0, cw, ch, ' ', A(TEXT, PANEL));
    p[0] = 0; if (!live) { prompt(p); } pl = slen(p); if (!live) scat(p, t->in);
    n = live ? 0 : (slen(p) + cw) / cw; z = o = t->len; have = n;
    need = ch + t->back;
    while (o && have < need) {                                   /* walk back over whole lines until the window is full */
        u32 q = o - 1; while (q && at(q - 1) != '\n') q--;
        l = o - q - (at(o - 1) == '\n'); if (at(q) == 1) l--; have += l > cw ? (l + cw - 1) / cw : 1; o = q;
    }
    if (have < need && t->back) { t->back = have > ch ? have - ch : 0; need = ch + t->back; }
    y = have > need ? need - have : 0; x = 0; a = A(TEXT, PANEL);
    for (; o < z; o++) {
        u8 k = at(o); if (k == '\n') { y++; x = 0; a = A(TEXT, PANEL); continue; }
        if (k == 1 && !x) { a = A(ACC, PANEL); continue; }
        if (x == cw) x = 0, y++;
        if (y >= 0) put(x, y, k < ' ' ? ' ' : k, a);
        x++;
    }
    if (live) { if (x == cw) x = 0, y++; put(x, y, ' ', A(BG, ACC)); }
    else {
        for (l = 0; p[l]; l++) put(l % cw, y + l / cw, p[l], A(l < pl ? ACC : BRIGHT, PANEL));
        l = pl + t->cur; if (foc) put(l % cw, y + l / cw, t->cur < t->n ? t->in[t->cur] : ' ', A(BG, ACC));
    }
    t = ot; begin(was);
}
