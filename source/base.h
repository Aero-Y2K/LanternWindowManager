/* ---------------------------------------------------------------------------
   base.h - the floor everything stands on: start-up, interrupts, far memory,
   coroutines, and a tiny printf.  No C library is used anywhere.
   ------------------------------------------------------------------------ */
typedef unsigned char u8;  typedef unsigned short u16;  typedef unsigned long u32;
typedef signed char s8;    typedef short s16;
#include <stdarg.h>
#define FS __seg_fs          /* the window's own memory block (set with setfs) */
#define GS __seg_gs          /* the off-screen copy of the display             */

#ifndef NIGHT
asm(".section .start,\"ax\"\n.code16\n.globl _start\n_start:\n"
    " cld\n movw %ds,%bx\n movw %cs,%ax\n addw $_cparas,%ax\n movw %ax,%ds\n movw %ax,%es\n movw %ax,%ss\n"
    " movl $0xCFFC,%esp\n"
    " movl $_bss,%edi\n movl $_ebss,%ecx\n subl %edi,%ecx\n xorl %eax,%eax\n"
    " addr32 rep stosb\n movw %bx,(psp)\n"
    " movw %ds,%cs:(isave+4)\n movw %ds,%cs:dseg\n"
    " calll cmain\n movw $0x4C00,%ax\n int $0x21\n"
    /* critical-error and Ctrl-C handlers: fail quietly, never drop to DOS */
    ".globl int24\nint24: movb $3,%al\n iretw\n"
    ".globl int23\nint23: iretw\ndseg: .word 0\n"

    /* keyboard hook: notes whether the arrow keys are held, then lets the BIOS carry on */
    ".globl int9\nint9: pushw %ax\n inb $0x60,%al\n"
    " cmpb $0x4B,%al\n jne 1f\n movb $1,%cs:heldl\n1: cmpb $0xCB,%al\n jne 1f\n movb $0,%cs:heldl\n"
    "1: cmpb $0x4D,%al\n jne 1f\n movb $1,%cs:heldr\n1: cmpb $0xCD,%al\n jne 1f\n movb $0,%cs:heldr\n"
    /* and whether Shift was down when a cursor key was pressed, in case we only look later */
    "1: cmpb $0x47,%al\n jb 1f\n cmpb $0x53,%al\n ja 1f\n pushw %ds\n movw $0x40,%ax\n movw %ax,%ds\n movb 0x17,%al\n popw %ds\n andb $3,%al\n movb %al,%cs:shiftat\n"
    "1: popw %ax\n ljmpw *%cs:old9\n"
    "old9: .long 0\nheldl: .byte 0\nheldr: .byte 0\nshiftat: .byte 0\n"

    /* intr(n, regs*): call any interrupt with a full register set */
    ".globl intr\nintr:\n pushal\n pushw %ds\n pushw %es\n"
    " movl 40(%esp),%eax\n movb %al,%cs:(inum+1)\n jmp 1f\n1:\n"
    " movl 44(%esp),%esi\n pushl %esi\n"
    " movl %esp,%cs:(isave)\n"
    " movw 30(%esi),%es\n pushw 28(%esi)\n"
    " movl 0(%esi),%eax\n movl 4(%esi),%ebx\n movl 8(%esi),%ecx\n movl 12(%esi),%edx\n"
    " movl 20(%esi),%edi\n movl 24(%esi),%ebp\n movl 16(%esi),%esi\n"
    " popw %ds\n"
    "inum: int $0x21\n"
    " lssl %cs:isave,%esp\n"
    " pushfw\n pushw %ds\n pushl %esi\n pushw %cs:dseg\n popw %ds\n"
    " movl 8(%esp),%esi\n"
    " movl %eax,0(%esi)\n movl %ebx,4(%esi)\n movl %ecx,8(%esi)\n movl %edx,12(%esi)\n"
    " movl %edi,20(%esi)\n movl %ebp,24(%esi)\n movw %es,30(%esi)\n"
    " popl %eax\n movl %eax,16(%esi)\n popw 28(%esi)\n popw 32(%esi)\n"
    " popl %esi\n cld\n popw %es\n popw %ds\n popal\n retl\n"
    " .balign 4\nisave: .long 0\n .word 0\n"

    /* cosw(save*, to): hop to another stack */
    ".globl cosw\ncosw:\n movl 4(%esp),%eax\n movl 8(%esp),%edx\n"
    " pushl %ebp\n pushl %ebx\n pushl %esi\n pushl %edi\n"
    " movl %esp,(%eax)\n movl %edx,%esp\n"
    " popl %edi\n popl %esi\n popl %ebx\n popl %ebp\n retl\n.text\n.code16gcc\n");
#endif

extern u16 psp;                  /* DOS's own page about this program */
struct regs { u32 ax, bx, cx, dx, si, di, bp; u16 ds, es, flags; };
#ifdef NIGHT
void intr(int n, struct regs *r) __asm__("N_intr");      /* over the bridge: see share.h */
#else
void intr(int n, struct regs *r);
#endif
void cosw(u32 *save, u32 to);
extern void int24(void), int23(void), int9(void);
extern u8 _bss[], _ebss[];

static struct regs R;
static u16 myseg(void) { u16 s; asm("movw %%ds,%0" : "=r"(s)); return s; }
static void rinit(void) { R.ds = R.es = myseg(); }
static int dos(u16 ax) {                    /* INT 21h; returns 1 on error */
    R.ax = ax; R.ds = myseg(); if (!R.es) R.es = R.ds;
    intr(0x21, &R); R.es = 0; return R.flags & 1;
}
static void bios(int n, u16 ax) { R.ax = ax; R.ds = myseg(); if (!R.es) R.es = R.ds; intr(n, &R); R.es = 0; }

static inline void setfs(u16 s) { asm volatile("movw %0,%%fs" : : "r"(s) : "memory"); }
static inline void setgs(u16 s) { asm volatile("movw %0,%%gs" : : "r"(s) : "memory"); }
static inline u16 getfs(void) { u16 s; asm volatile("movw %%fs,%0" : "=r"(s) : : "memory"); return s; }
static inline void outb(u16 p, u8 v) { asm volatile("outb %0,%1" : : "a"(v), "Nd"(p)); }
static inline u8 inb(u16 p) { u8 v; asm volatile("inb %1,%0" : "=a"(v) : "Nd"(p)); return v; }

static u8 peekb(u16 seg, u16 off) { u16 o = getfs(); u8 v; setfs(seg); v = *(volatile FS u8 *)(u32)off; setfs(o); return v; }
static u16 peekw(u16 seg, u16 off) { return peekb(seg, off) | peekb(seg, off + 1) << 8; }
static u16 ticks(void) { return peekw(0x40, 0x6C); }

/* near <- fs:off   and   fs:off <- near */
static void fget(void *d, u32 s, u32 n) {
    asm volatile("addr32 rep movsb %%fs:(%%esi),%%es:(%%edi)" : "+D"(d), "+S"(s), "+c"(n) : : "memory");
}
static void fput(u32 d, const void *s, u32 n) {
    asm volatile("pushw %%es\n pushw %%fs\n popw %%es\n addr32 rep movsb\n popw %%es"
                 : "+D"(d), "+S"(s), "+c"(n) : : "memory");
}
static void fmove(u32 d, u32 s, u32 n) {    /* overlapping move inside fs */
    if (!n || d == s) return;
    if (d < s)
        asm volatile("pushw %%es\n pushw %%fs\n popw %%es\n addr32 rep movsb %%fs:(%%esi),%%es:(%%edi)\n popw %%es"
                     : "+D"(d), "+S"(s), "+c"(n) : : "memory");
    else {
        d += n - 1; s += n - 1;
        asm volatile("pushw %%es\n pushw %%fs\n popw %%es\n std\n addr32 rep movsb %%fs:(%%esi),%%es:(%%edi)\n cld\n popw %%es"
                     : "+D"(d), "+S"(s), "+c"(n) : : "memory");
    }
}
static void ffill(u32 d, u8 v, u32 n) {
    asm volatile("pushw %%es\n pushw %%fs\n popw %%es\n addr32 rep stosb\n popw %%es"
                 : "+D"(d), "+c"(n) : "a"(v) : "memory");
}

#ifndef NIGHT
u16 psp;
#endif
void *memset(void *d, int c, unsigned n) { u8 *p = d; while (n--) { *p++ = c; asm volatile(""); } return d; }
void *memcpy(void *d, const void *s, unsigned n) { u8 *p = d; const u8 *q = s; while (n--) { *p++ = *q++; asm volatile(""); } return d; }
static int slen(const char *s) { int n = 0; while (s[n]) n++; return n; }
static void scpy(char *d, const char *s) { while ((*d++ = *s++)); }
static void scat(char *d, const char *s) { scpy(d + slen(d), s); }
static char up(char c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
static char lowc(char c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int icmp(const char *a, const char *b) {
    while (*a && up(*a) == up(*b)) a++, b++;
    return (u8)up(*a) - (u8)up(*b);
}
static int isub(const char *h, const char *n) {      /* does h contain n? */
    for (; ; h++) { int i = 0; while (n[i] && up(h[i]) == up(n[i])) i++; if (!n[i]) return 1; if (!*h) return 0; }
}

/* %d %u %s %c with optional '-', '0' and width.  All numbers are 32 bit. */
static char *vfmt(char *o, const char *f, va_list v) {
    for (; *f; f++) {
        char b[12]; const char *s; int w = 0, left = 0, n; char pad = ' ';
        if (*f != '%') { *o++ = *f; continue; }
        f++;
        if (*f == '-') left = 1, f++;
        if (*f == '0') pad = '0', f++;
        while (*f >= '0' && *f <= '9') w = w * 10 + *f++ - '0';
        if (*f == 's') s = va_arg(v, char *);
        else if (*f == 'c') { b[0] = va_arg(v, int); b[1] = 0; s = b; }
        else if (*f == 'd' || *f == 'u') {
            u32 x = va_arg(v, u32); int neg = 0; char *p = b + 11;
            if (*f == 'd' && (long)x < 0) neg = 1, x = -x;
            *p = 0; do *--p = '0' + x % 10; while (x /= 10);
            if (neg) *--p = '-';
            s = p;
        } else { *o++ = *f; continue; }
        n = slen(s);
        if (!left) while (w-- > n) *o++ = pad;
        while (*s) *o++ = *s++;
        if (left) while (w-- > n) *o++ = ' ';
    }
    *o = 0; return o;
}
static char *fmt(char *o, const char *f, ...) { va_list v; va_start(v, f); o = vfmt(o, f, v); va_end(v); return o; }

static u16 dalloc(u16 paras) { R.bx = paras; return dos(0x4800) ? 0 : (u16)R.ax; }
static void dfree(u16 seg) { if (seg) { R.es = seg; dos(0x4900); } }
static u16 memfree(void) { R.bx = 0xFFFF; dos(0x4800); return ((u32)(u16)R.bx) >> 6; } /* KB */

static u32 rng = 1;
static u16 rnd(u16 n) { rng = rng * 1103515245u + 12345; return n ? ((rng >> 16) & 0x7FFF) % n : 0; }

/* files */
static u8 dta[44];
static int held(void) {        /* -1 left arrow is down, 1 right, 0 neither or both */
    u8 l, r; asm volatile("movb %%cs:heldl,%0\n movb %%cs:heldr,%1" : "=q"(l), "=q"(r)); return r - l; }
static int shiftkey(void) { u8 s; asm volatile("movb %%cs:shiftat,%0" : "=q"(s)); return s; }
static void setdta(void) { R.dx = (u32)dta; dos(0x1A00); }
static int findfirst(const char *p, u16 attr) { setdta(); R.dx = (u32)p; R.cx = attr; return !dos(0x4E00); }
static int findnext(void) { return !dos(0x4F00); }
static int fopen_(const char *p) { R.dx = (u32)p; return dos(0x3D00) ? -1 : (u16)R.ax; }
static int openat(const char *p, int m) { R.dx = (u32)p; return dos(0x3D00 | m) ? -1 : (u16)R.ax; }
static int fcreate(const char *p) { R.dx = (u32)p; R.cx = 0; return dos(0x3C00) ? -1 : (u16)R.ax; }
static int fread_(int h, void *b, u16 n) { R.bx = h; R.cx = n; R.dx = (u32)b; return dos(0x3F00) ? -1 : (u16)R.ax; }
static int fwrite_(int h, const void *b, u16 n) { if (!n) return 0; R.bx = h; R.cx = n; R.dx = (u32)b; return dos(0x4000) ? -1 : (u16)R.ax; }
static void fclose_(int h) { R.bx = h; dos(0x3E00); }
static int exists(const char *p) { return findfirst(p, 0x37); }
static int frename(const char *a, const char *b) { R.dx = (u32)a; R.di = (u32)b; return !dos(0x5600); }
static int fdelete(const char *a) { R.dx = (u32)a; return !dos(0x4100); }
static int fmkdir(const char *a) { R.dx = (u32)a; return !dos(0x3900); }
static int frmdir(const char *a) { R.dx = (u32)a; return !dos(0x3A00); }
