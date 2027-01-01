/* ---------------------------------------------------------------------------
   share.h - what both halves of the program need to agree on.

   A real-mode code segment holds 64 KB and Lantern outgrew it, so Nightjar
   (night.c) lives in a second one.  Data and stack are shared; calls between
   the halves go through the small bridges at the bottom of this file.
   ------------------------------------------------------------------------ */
#ifdef NIGHT
#define VAR extern
#else
#define VAR
#endif
enum { BG, PANEL, LINE, DIM, TEXT, BRIGHT, ACC, ACCD, TEAL, RED, GREEN, BLUE, PINK, BTN, TEALD, BAR };
#define A(f,b) ((f)|((b)<<4))

enum { K_UP = 0x148, K_DN = 0x150, K_LT = 0x14B, K_RT = 0x14D, K_HOME = 0x147, K_END = 0x14F, K_PGUP = 0x149,
       K_PGDN = 0x151, K_DEL = 0x153, K_STAB = 0x10F, K_F1 = 0x13B, K_AUP = 0x198, K_ADN = 0x1A0, K_ALT = 0x19B,
       K_ART = 0x19D, K_A1 = 0x178, K_ENTER = 13, K_ESC = 27, K_TAB = 9, K_BS = 8 };
#define MAXW 10
#define MAXF 200
#define MAXD 400
#define NWS  5
enum { AP_FILES, AP_SORT, AP_EDIT, AP_CLOCK, AP_FLIES, AP_SNAKE, AP_HELP, AP_BRICKS, AP_NIGHT, AP_TERM, NAPP };

struct frec { char name[13]; u8 attr; u16 time, date; u32 size; u8 rank, pile; } __attribute__((packed));   /* 24 bytes */
struct files { char path[68]; u16 n, sel, top; };
struct sorter {
    char path[68]; u8 deck, key, alg, speed, state, n, co, place, view, by, npile, sorted;
    u8 h1, h2, mv; u16 sel, top, rows; u32 cmps, moves; u16 sub; char note[44];
    u8 ord[MAXF], tmp[MAXF];
};
struct edit { char path[84]; u16 len, cur, top, want; u8 dirty, ro;
    u16 anc, cap, ucap, left, upos, uend, usave, lnoff, lnnum, words, wpos, wacc, lastw, lasth; u8 merge, lf, stale; };   /* this line: Nightjar only */
struct flies { u8 n, sync; u16 t; u16 x[24], y[24]; s8 vx[24], vy[24]; u8 ph[24], gl[24]; };
struct snake { u8 w, h, dir, ndir, dead, t; u8 fx, fy; u16 len, best; u8 x[250], y[250]; };
struct ball { s16 x, y, vx, vy; u8 on, tx, ty; };                        /* 1/64ths of a half-height pixel */
struct bricks { u8 w, h, state, lives, level, left, slow, wide, combo; s16 pad; u16 score; struct ball b[4]; struct { u8 kind, x; s16 y; } gift[3]; u8 g[6][10]; };
struct help { u16 top; };
struct shell { char path[68]; u16 len, back; u8 n, cur, h, tab, from; char in[90]; };      /* from: the desktop to go back to, plus 1 */
struct btn { u8 x, y, w, id; char hot; };
struct win {
    u8 used, app, ws, dirty, x, y, w, h, zone, nb, bsel, btop;
    u16 seg, seg2, seg3;
    struct btn b[12];
    union { struct files f; struct sorter s; struct edit e; struct flies fl; struct snake sn; struct bricks br; struct help h; struct shell t; } u;
};
VAR struct win wins[MAXW];
struct node { s8 par, a, b, win; u8 used, dir, ratio, x, y, w, h; };
VAR struct { u8 magic, theme, sound, size; u16 best[2]; u8 view, ed; } cfg;     /* view: 1 no wrap, 2 line numbers.  ed: editor picked last */
VAR u8 SH, SW;                           /* screen rows and columns: 80, or 100 on wide monitors */
VAR u8 cx, cy, cw, ch;                   /* current clip box */
VAR u8 mx, my, mdouble;                  /* mouse */
VAR char startdir[68], homedir[68], comspec[68], dtext[400];
VAR struct { u8 h, m, s, mo, d; u16 y; } now;

#define BB ((GS u16 *)0)
static void put(int x, int y, int c, int a) {
    if ((unsigned)x < cw && (unsigned)y < ch) BB[(cy + y) * SW + cx + x] = (u8)c | a << 8;
}
static int str(int x, int y, const char *s, int a) { while (*s) put(x++, y, *s++, a); return x; }
static void fill(int x, int y, int w, int h, int c, int a) {
    int i; for (; h > 0; h--, y++) for (i = 0; i < w; i++) put(x + i, y, c, a);
}
static int strf(int x, int y, int a, const char *f, ...) {
    char b[120]; va_list v; va_start(v, f); vfmt(b, f, v); va_end(v); return str(x, y, b, a);
}

/* ---- bridges ----
   A call pushes a return address that only makes sense in the caller's own
   segment.  A bridge puts that aside (on a little stack of its own, so calls
   can nest), leaves the arguments where they are, and hops across. */
#define BRIDGE(from, to, toseg, fromseg, name) \
  asm(".section .text.bridge_" from ",\"ax\"\n.code16\n.globl " from "_" #name "\n" from "_" #name ":\n" \
      " popl %eax\n movl farsp,%edx\n movl %eax,(%edx)\n addl $4,farsp\n" \
      " pushl $" to "_back\n pushw " toseg "\n pushw $" #name "\n lretw\n.text\n.code16gcc\n")
#define LANDING(me, other, otherseg) \
  asm(".section .text.bridge_" me ",\"ax\"\n.code16\n.globl " me "_back\n" me "_back:\n pushw " otherseg "\n pushw $" other "_home\n lretw\n" \
      ".globl " me "_home\n" me "_home:\n subl $4,farsp\n movl farsp,%ecx\n pushl (%ecx)\n retl\n.text\n.code16gcc\n")
VAR u16 mainseg, nightseg; VAR u32 *farsp;
#ifdef NIGHT
#define OUT(ret, name, args) ret name args __asm__("N_" #name); BRIDGE("N", "M", "mainseg", "nightseg", name)
#define IN(ret, name, args)  ret name args
LANDING("N", "M", "mainseg");
BRIDGE("N", "M", "mainseg", "nightseg", intr);
#else
#define OUT(ret, name, args) ret name args
#define IN(ret, name, args)  ret name args __asm__("M_" #name); BRIDGE("M", "N", "nightseg", "mainseg", name)
LANDING("M", "N", "nightseg");
#endif
/* Nightjar uses these from the desktop... */
OUT(int, xdialog, (const char *title, const char *text, const char *btns, char *in, int max));      /* max + 256: typing replaces what is there */
OUT(int, xmenu, (const char *title, const char *const *items, int n, int x, int y));      /* -1 Esc, -2 left, -3 right, -4 clicked the menu row */
OUT(void, xsay, (const char *s));
OUT(void, xbuttons, (struct win *w, const char *const *names, int n));
OUT(int, xfocused, (struct win *w));
OUT(void, xrefresh, (void));
OUT(void, xclose, (struct win *w));
OUT(void, xtime, (void));
OUT(int, xshift, (int click));
OUT(struct win *, xopen, (const char *path));
OUT(void, xframe, (struct win *w));                      /* draw one window right now */
OUT(void, xguard, (int done));                           /* around work done in the middle of another program */
OUT(void, xchild, (int stage, char *path));              /* 0 before a program runs, 1 after, 2 after one that used the screen */
OUT(void, xprompt, (const char *path));
/* ...and the desktop uses these from Nightjar */
IN(int, nopen, (struct win *w, const char *path));
IN(void, ndraw, (struct win *w));
IN(int, nkey, (struct win *w, int k));
IN(void, nmenu, (struct win *w, int which));
IN(void, nmouse, (struct win *w, int x, int y, int held));
IN(void, ntick, (struct win *w));
IN(int, nsave, (struct win *w, int as));
IN(int, topen, (struct win *w));
IN(void, tdraw, (struct win *w));
IN(int, tkey, (struct win *w, int k));
