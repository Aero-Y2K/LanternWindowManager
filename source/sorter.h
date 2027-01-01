/* ---------------------------------------------------------------------------
   sorter.h - seven early sorting algorithms, each running as a coroutine so
   you can watch (or race) them, and a topic sorter built from 1950s-70s
   library science: word counts, rare-word weighting, and joining the most
   similar piles until nothing similar is left.
   ------------------------------------------------------------------------ */
#define PILE0 4800                       /* layout of a sorter's memory block */
#define ROWS0 8384
#define KEYS0 8920
#define SORTPARAS 760
#define MAXP 60
struct pile { char name[13]; u8 n; char words[42]; };                     /* 56 bytes */

/* ---- coroutines ---- */
#define NCO 4
#define COSTK 1100
static struct { u32 sp; struct win *w; } co[NCO];
static u8 costack[NCO][COSTK] __attribute__((aligned(4)));
static u32 mainsp; static int coidx;
static void yield(void) { cosw(&co[coidx].sp, mainsp); asm volatile("" : : : "memory"); }
static void coresume(int i) { coidx = i; cosw(&mainsp, co[i].sp); asm volatile("" : : : "memory"); }
static void (*coentry)(struct win *);
static void costart_(void) {
    int i = coidx; void (*f)(struct win *) = coentry; f(co[i].w);
    co[i].w->u.s.co = 0; co[i].w = 0;
    for (;;) yield();
}
static int spawn(struct win *w, void (*f)(struct win *)) {
    int i; u32 *s; for (i = 0; i < NCO && co[i].w; i++);
    if (i == NCO) { say("Four sorters are busy already. Let one finish first."); return 0; }
    s = (u32 *)(costack[i] + COSTK) - 6; s[0] = s[1] = s[2] = s[3] = 0; s[4] = (u32)costart_;
    co[i].sp = (u32)s; co[i].w = w; w->u.s.co = i + 1; coentry = f; coresume(i); return 1;
}
static u16 simseg; static struct win *topicwin;
static void costop(struct win *w) {
    if (w->u.s.co) { co[w->u.s.co - 1].w = 0; w->u.s.co = 0; }
    if (topicwin == w) { dfree(simseg); simseg = 0; topicwin = 0; }
}

/* ---- directory loading, shared with the file browser ---- */
static void getrec(struct win *w, int i, struct frec *r) { setfs(w->seg); fget(r, i * 24, 24); }
static void putrec(struct win *w, int i, struct frec *r) { setfs(w->seg); fput(i * 24, r, 24); }
static int ownfile(const char *n) { return isub(n, "LANTERN.") || !icmp(n, "SORTED.TXT"); }
static void dtarec(struct frec *r) {
    memset(r, 0, sizeof *r); r->attr = dta[21]; r->time = *(u16 *)(dta + 22); r->date = *(u16 *)(dta + 24); r->size = *(u32 *)(dta + 26);
    memcpy(r->name, dta + 30, 13); r->name[12] = 0;
}

enum { BY_NAME, BY_SIZE, BY_DATE, BY_TYPE, NKEY };
static const char *const keyname[NKEY] = { "Name", "Size", "Date", "Type" };
enum { AL_BUBBLE, AL_INSERT, AL_SHELL, AL_MERGE, AL_QUICK, AL_HEAP, AL_CARDS, NALG };
static const char *const algname[NALG] = { "Bubble", "Insertion", "Shell", "Merge", "Quick", "Heap", "Cards" };
static const char *const algabout[NALG] = {
    "Bubble sort, 1956. Swap neighbors, repeat, repeat.",
    "Insertion sort, 1946. The way you sort a hand of cards.",
    "Shell sort, 1959. Donald Shell: long jumps first.",
    "Merge sort, 1945. John von Neumann, for the EDVAC.",
    "Quicksort, 1959. Tony Hoare: pick one, split, repeat.",
    "Heapsort, 1964. J. W. J. Williams: a tree in a list.",
    "Card sort, 1900s. Hollerith's machines: no comparing!" };
static const char *const speedname[4] = { "Slow", "Normal", "Fast", "Flat out" };
static const char *const pilename[3] = { "Topic", "Type", "Year" };

static void mkkeys(struct win *w) {          /* 15-byte sort keys, so every method compares the same thing */
    struct sorter *s = &w->u.s; struct frec r; u8 k[16]; int i, j, e; u32 v;
    for (i = 0; i < s->n; i++) {
        getrec(w, i, &r); memset(k, 0, 16);
        if (s->deck) k[0] = r.rank / 10, k[1] = r.rank % 10;
        else {
            u8 nm[11]; memset(nm, ' ', 11);
            for (j = e = 0; r.name[j]; j++) if (r.name[j] == '.') e = 8; else if (e < 11) nm[e++] = r.name[j];
            v = s->key == BY_SIZE ? r.size : (u32)r.date << 16 | r.time;
            if (s->key == BY_SIZE || s->key == BY_DATE) { for (j = 0; j < 4; j++) k[j] = v >> (24 - j * 8); memcpy(k + 4, nm, 11); }
            else if (s->key == BY_TYPE) { memcpy(k, nm + 8, 3); memcpy(k + 3, nm, 8); }
            else memcpy(k, nm, 11);
        }
        fput(KEYS0 + i * 16, k, 16);
    }
}
static int keycmp(struct win *w, int a, int b) {
    FS u8 *p, *q; int i; setfs(w->seg); p = (FS u8 *)(KEYS0 + a * 16); q = (FS u8 *)(KEYS0 + b * 16);
    for (i = 0; i < 15; i++) if (p[i] != q[i]) return p[i] < q[i] ? -1 : 1;
    return 0;
}
static u8 rankof(struct win *w, int i) { setfs(w->seg); return *(FS u8 *)(i * 24 + 22); }

static void ranks(struct win *w) {           /* final positions, only used to size the bars */
    struct sorter *s = &w->u.s; static u8 o[MAXF]; int i, j, g, t;
    if (s->deck) return;
    for (i = 0; i < s->n; i++) o[i] = i;
    for (g = s->n / 2; g; g /= 2) for (i = g; i < s->n; i++) { t = o[i]; for (j = i; j >= g && keycmp(w, t, o[j - g]) < 0; j -= g) o[j] = o[j - g]; o[j] = t; }
    setfs(w->seg); for (i = 0; i < s->n; i++) *(FS u8 *)(o[i] * 24 + 22) = i;
}
static void sortload(struct win *w) {
    struct sorter *s = &w->u.s; char p[90]; struct frec r; int ok, i, j, t, skipped = 0;
    costop(w); s->n = 0; s->state = s->view = s->sorted = 0; s->sel = s->top = 0; s->cmps = s->moves = 0; s->npile = 0; s->note[0] = 0;
    if (s->deck) { s->n = 36; for (i = 0; i < 36; i++) { memset(&r, 0, 24); r.rank = i; putrec(w, i, &r); s->ord[i] = i; } }
    else {
        fmt(p, "%s*.*", s->path);
        for (ok = findfirst(p, 0x21); ok; ok = findnext()) {
            dtarec(&r); if (r.attr & 0x1E || ownfile(r.name)) continue;
            if (s->n == MAXF) { skipped++; continue; }
            putrec(w, s->n, &r); s->ord[s->n] = s->n; s->n++;
        }
        fmt(p, "%sLANTERN.UND", s->path); s->mv = exists(p);
        if (skipped) say("This sorter handles %d files at a time; %d were left out.", MAXF, skipped);
    }
    for (i = s->n - 1; i > 0; i--) { j = rnd(i + 1); t = s->ord[i]; s->ord[i] = s->ord[j]; s->ord[j] = t; }   /* tip out the drawer */
    mkkeys(w); ranks(w); w->dirty = 1; s->h1 = s->h2 = 255;
}

/* ---- the algorithms ---- */
static u8 raceplace;
static void step(struct win *w, int i, int j, int moved) {
    struct sorter *s = &w->u.s; s->h1 = i; s->h2 = j; s->state = moved ? 2 : 1;
    if (moved && isfocused(w) && s->speed < 3 && i < s->n) note(rankof(w, s->ord[i]), s->n);
    yield();
}
static int less(struct win *w, int i, int j) { struct sorter *s = &w->u.s; int c = keycmp(w, s->ord[i], s->ord[j]); s->cmps++; step(w, i, j, 0); return c < 0; }
static void swap(struct win *w, int i, int j) { struct sorter *s = &w->u.s; u8 t = s->ord[i]; if (i == j) return; s->ord[i] = s->ord[j]; s->ord[j] = t; s->moves += 2; step(w, i, j, 1); }
static void place(struct win *w, int i, int v) { struct sorter *s = &w->u.s; s->ord[i] = v; s->moves++; step(w, i, 255, 1); }

static void a_bubble(struct win *w, int n) {
    int i, end = n, last;
    while (end > 1) { for (i = 1, last = 0; i < end; i++) if (less(w, i, i - 1)) swap(w, i, i - 1), last = i; end = last; }
}
static void a_shell(struct win *w, int n, int g) {
    int i, j; for (; g; g = g == 2 ? 1 : g * 5 / 11) for (i = g; i < n; i++) for (j = i; j >= g && less(w, j, j - g); j -= g) swap(w, j, j - g);
}
static void a_merge(struct win *w, int n) {
    struct sorter *s = &w->u.s; int z, l, m, r, i, j, k;
    for (z = 1; z < n; z *= 2) for (l = 0; l + z < n; l += 2 * z) {
        m = l + z; r = m + z > n ? n : m + z;
        for (i = l, j = m, k = l; k < r; k++) s->tmp[k] = i < m && (j >= r || !less(w, j, i)) ? s->ord[i++] : s->ord[j++];
        for (k = l; k < r; k++) if (s->ord[k] != s->tmp[k]) place(w, k, s->tmp[k]);
    }
}
static void a_quick(struct win *w, int n) {
    u8 lo[12], hi[12]; int sp = 1, l, r, i, p; lo[0] = 0; hi[0] = n - 1;
    while (sp) {
        l = lo[--sp]; r = hi[sp];
        while (l < r) {
            swap(w, (l + r) / 2, r);
            for (p = i = l; i < r; i++) if (less(w, i, r)) swap(w, i, p++);
            swap(w, p, r);
            if (p - l > r - p) { if (p - 1 > l) lo[sp] = l, hi[sp++] = p - 1; l = p + 1; }
            else { if (p + 1 < r) lo[sp] = p + 1, hi[sp++] = r; r = p - 1; }
        }
    }
}
static void sift(struct win *w, int i, int n) {
    int c; while ((c = 2 * i + 1) < n) { if (c + 1 < n && less(w, c, c + 1)) c++; if (!less(w, i, c)) return; swap(w, i, c); i = c; }
}
static void a_heap(struct win *w, int n) {
    int i; for (i = n / 2 - 1; i >= 0; i--) sift(w, i, n);
    for (i = n - 1; i > 0; i--) { swap(w, 0, i); sift(w, 0, i); }
}
static u8 cardbyte(struct win *w, int f, int p) { setfs(w->seg); return *(FS u8 *)(KEYS0 + f * 16 + p); }
static void a_cards(struct win *w, int n) {      /* one pass per key column, last column first */
    struct sorter *s = &w->u.s; int p, i, k, c, next, same;
    for (p = 14; p >= 0; p--) {
        for (i = same = 1; i < n; i++) if (cardbyte(w, s->ord[i], p) != cardbyte(w, s->ord[0], p)) { same = 0; break; }
        if (same) continue;
        for (c = 0, k = 0; c < 256; c = next) {  /* empty the pockets in order */
            next = 256;
            for (i = 0; i < n; i++) { int v = cardbyte(w, s->ord[i], p); if (v == c) s->tmp[k++] = s->ord[i]; else if (v > c && v < next) next = v; }
        }
        for (i = 0; i < n; i++) place(w, i, s->tmp[i]);
    }
}
static void sortjob(struct win *w) {
    struct sorter *s = &w->u.s; int n = s->n;
    switch (s->alg) {
        case AL_BUBBLE: a_bubble(w, n); break;   case AL_INSERT: a_shell(w, n, 1); break;
        case AL_SHELL: a_shell(w, n, n / 2 ? n / 2 : 1); break;   case AL_MERGE: a_merge(w, n); break;
        case AL_QUICK: a_quick(w, n); break;     case AL_HEAP: a_heap(w, n); break;
        case AL_CARDS: a_cards(w, n); break;
    }
    s->state = 3; s->h1 = s->h2 = 255; s->sorted = 1; s->sel = s->top = 0; w->dirty = 1;
    if (s->deck) s->place = ++raceplace;
    if (isfocused(w)) snd(523, 6);
}
static void sortgo(struct win *w) {
    struct sorter *s = &w->u.s; int i, j, t;
    if (s->co) { costop(w); s->state = 0; s->h1 = s->h2 = 255; w->dirty = 1; return; }
    if (s->n < 2) { alert("Sorter", "There aren't enough files here to sort.\nPick a folder with F2, Files, then press S\nor try Sample papers in the menu."); return; }
    s->view = 0; s->cmps = s->moves = 0; s->place = 0;
    if (s->sorted) for (i = s->n - 1; i > 0; i--) { j = rnd(i + 1); t = s->ord[i]; s->ord[i] = s->ord[j]; s->ord[j] = t; }
    s->sorted = 0; w->zone = 0; mkkeys(w); ranks(w); spawn(w, sortjob);
}

/* ------------------------------------------------------------------------
   piles
   --------------------------------------------------------------------- */
#define NDICT 2048                       /* must be a power of two */
#define TF0   32768u                     /* after the dictionary: word counts */
#define SC0   34816u                     /* and a scratch row of weights */
#define NTERM 48
struct term { u16 id; u8 w, tf; };
struct dent { char w[12]; u16 df, pad; };
static struct { u16 n, words; u8 clus[MAXF], size[MAXF], bv[MAXF], bi[MAXF], text[MAXF]; } T;
static struct term tv[NTERM];
static u8 tbuf[512];
static const char stopw[] = "the and for are but not you all any can had her was one our out day get has him his how man new now old see two way who its did yes she too use that with have this will your from they know want been good much some time very when come here just like long make many over such take than them well were what into more only other then these also back after about which their there would could should each where does being because before through most must where while every still even never always again little made went said upon under both same those off own few got put let may might shall nor per via onto until though although yet ever once quite rather almost around away down left right first last next another nothing something anything everything keep keeps kept need needs look looks looked thing things";

static void getpile(struct win *w, int i, struct pile *p) { setfs(w->seg); fget(p, PILE0 + i * 56, 56); }
static void putpile(struct win *w, int i, struct pile *p) { setfs(w->seg); fput(PILE0 + i * 56, p, 56); }
static void getdent(struct win *w, int i, struct dent *d) { setfs(w->seg2); fget(d, i * 16, 16); }

/* rows on screen: (255,pile) is a heading, (pile,file) a file; pile 254 = left alone */
static void addrow(struct win *w, int a, int b) { struct sorter *s = &w->u.s; setfs(w->seg); *(FS u16 *)(ROWS0 + s->rows * 2) = a | b << 8; s->rows++; }
static void getrow(struct win *w, int i, u8 *a, u8 *b) { u16 v; setfs(w->seg); v = *(FS u16 *)(ROWS0 + i * 2); *a = v; *b = v >> 8; }
static u8 pileof(struct win *w, int f) { setfs(w->seg); return *(FS u8 *)(f * 24 + 23); }
static void setpile(struct win *w, int f, int p) { setfs(w->seg); *(FS u8 *)(f * 24 + 23) = p; }
static void buildrows(struct win *w) {
    struct sorter *s = &w->u.s; int p, i, any = 0; s->rows = 0;
    for (p = 0; p < s->npile; p++) { addrow(w, 255, p); for (i = 0; i < s->n; i++) if (pileof(w, i) == p) addrow(w, p, i); }
    for (i = 0; i < s->n; i++) if (pileof(w, i) == 254) { if (!any++) addrow(w, 255, 254); addrow(w, 254, i); }
    if (s->sel >= s->rows) s->sel = 0;
    w->dirty = 1;
}
static void clustopiles(struct win *w) {     /* T.clus -> numbered piles; pairs and up only */
    struct sorter *s = &w->u.s; int i, j, np = 0; struct pile p;
    for (i = 0; i < s->n; i++) setpile(w, i, 254);
    for (i = 0; i < s->n && np < MAXP; i++) if (T.clus[i] == i && T.size[i] > 1) {
        for (j = 0; j < s->n; j++) if (T.clus[j] == i) setpile(w, j, np);
        memset(&p, 0, 56); fmt(p.name, "PILE%d", np + 1); p.n = T.size[i]; putpile(w, np++, &p);
    }
    s->npile = np; buildrows(w);
}

static int isqrt(u32 v) { u32 r = 0, b = 1UL << 30; while (b > v) b >>= 2; for (; b; b >>= 2) if (v >= r + b) v -= r + b, r = (r >> 1) + b; else r >>= 1; return r; }
static int lg8(u32 x) { int k = 0; u32 y = x; while (y >= 2) y >>= 1, k++; return k * 8 + (((x - (1UL << k)) << 3) >> k); }

/* find a word in the dictionary, adding it if it is new.  -1 when full */
static int lookup(struct win *w, const char *t) {
    u32 h = 5381, e[3]; int i, tries; const u8 *q = (const u8 *)t; struct dent d;
    memset(&d, 0, 16); for (i = 0; t[i]; i++) { h = h * 33 ^ q[i]; d.w[i] = t[i]; }
    memcpy(e, d.w, 12); h = (h ^ h >> 11) & (NDICT - 1); setfs(w->seg2);
    for (tries = 0; tries < 200; tries++, h = (h + 1) & (NDICT - 1)) {
        FS u32 *f = (FS u32 *)(h * 16);
        if (f[0] == e[0] && f[1] == e[1] && f[2] == e[2]) return h;
        if (!f[0]) { if (T.words >= NDICT * 7 / 8) return -1; T.words++; fput(h * 16, &d, 16); return h; }
    }
    return -1;
}
static void addword(struct win *w, char *t, int n) {
    int h; if (n < 3) return;
    if (n > 11) n = 11;
    t[n] = 0;
    if (n > 4 && t[n - 1] == 's' && t[n - 2] != 's' && t[n - 2] != 'u' && t[n - 2] != 'i') {   /* plurals join singulars */
        if (t[n - 2] == 'e' && t[n - 3] == 'i') { t[n - 3] = 'y'; t[n - 2] = 0; } else t[n - 1] = 0;
    }
    h = lookup(w, t); if (h < 0) return;
    if (*(FS u16 *)(h * 16 + 12) == 0xFFFF) return;                    /* stopword */
    if (*(FS u8 *)(TF0 + h) < 255) (*(FS u8 *)(TF0 + h))++;
}
static int readdoc(struct win *w, int i) {   /* count the words of one document */
    struct sorter *s = &w->u.s; struct frec r; char p[90], t[14]; int h, n = 0, k, got, chunks, j, nt = 0, lo; u8 c;
    getrec(w, i, &r); fmt(p, "%s%s", s->path, r.name); setfs(w->seg2); ffill(TF0, 0, NDICT); memset(tv, 0, sizeof tv);
    if ((h = fopen_(p)) < 0) return 0;
    for (chunks = 0; chunks < 32 && (got = fread_(h, tbuf, 512)) > 0; chunks++) {
        for (k = 0; k < got; k++) {
            c = tbuf[k]; if (!c) { fclose_(h); return 0; }                /* a zero byte: not a text file */
            if (c >= 'A' && c <= 'Z') c += 32;
            if (c >= 'a' && c <= 'z') { if (n < 13) t[n++] = c; }
            else if (c != '\'' ) { if (n) addword(w, t, n); n = 0; }
        }
        fmt(s->note, "Reading %s", r.name); s->sub = i + 1; w->dirty = 1; yield();
    }
    if (n) addword(w, t, n);
    fclose_(h); setfs(w->seg2);
    for (k = 0; k < NDICT; k++) if ((c = *(FS u8 *)(TF0 + k))) {
        (*(FS u16 *)(k * 16 + 12))++;                                     /* one more document has this word */
        if (nt < NTERM) j = nt++;
        else { for (j = 0, lo = 1; lo < NTERM; lo++) if (tv[lo].tf < tv[j].tf) j = lo; if (tv[j].tf >= c) continue; }
        tv[j].id = k; tv[j].tf = c; tv[j].w = 0;
    }
    setfs(w->seg3); fput(i * NTERM * 4, tv, sizeof tv); return nt > 2;
}
static void weigh(struct win *w, int i, int n) {   /* rare words count for more; then scale to length 1 */
    u16 v[NTERM]; u32 sum = 0; int k, df, len;
    setfs(w->seg3); fget(tv, i * NTERM * 4, sizeof tv); setfs(w->seg2);
    for (k = 0; k < NTERM; k++) {
        v[k] = 0; if (!tv[k].tf) continue;
        df = *(FS u16 *)(tv[k].id * 16 + 12);
        if (df > 1) v[k] = (8 + lg8(tv[k].tf)) * lg8((u32)n * 2 / df + 1);
        sum += (u32)v[k] * v[k];
    }
    len = isqrt(sum); if (!len) len = 1;
    for (k = 0; k < NTERM; k++) tv[k].w = (u32)v[k] * 255 / len;
    setfs(w->seg3); fput(i * NTERM * 4, tv, sizeof tv);
}
static u8 simget(int a, int b) { setfs(simseg); return *(FS u8 *)((u32)a * MAXF + b); }
static void simset(int a, int b, int v) { setfs(simseg); *(FS u8 *)((u32)a * MAXF + b) = v; *(FS u8 *)((u32)b * MAXF + a) = v; }
static void bestfor(int i, int n) {
    int j, v, bv = 0, bi = i; setfs(simseg);
    for (j = 0; j < n; j++) if (T.size[j] && j != i) { v = *(FS u8 *)((u32)i * MAXF + j); if (v > bv) bv = v, bi = j; }
    T.bv[i] = bv; T.bi[i] = bi;
}
#ifndef ALIKE
#define ALIKE 45                         /* stop joining below this (255 = cosine 0.5) */
#endif

/* the words that hold a pile together: fills ids and scores, best first */
static int topwords(struct win *w, int pile, int file, u16 *id, u32 *sc, int want) {
    struct sorter *s = &w->u.s; int i, k, j, n = 0; u32 v;
    setfs(w->seg2); ffill(SC0, 0, NDICT * 2);
    for (i = 0; i < s->n; i++) if (pileof(w, i) == pile && i != file) {
        setfs(w->seg3); fget(tv, i * NTERM * 4, sizeof tv); setfs(w->seg2);
        for (k = 0; k < NTERM; k++) if (tv[k].w) *(FS u16 *)(SC0 + tv[k].id * 2) += tv[k].w;
    }
    if (file >= 0) { setfs(w->seg3); fget(tv, file * NTERM * 4, sizeof tv); setfs(w->seg2); }
    for (j = 0; j < (file >= 0 ? NTERM : NDICT); j++) {
        k = file >= 0 ? tv[j].id : j; setfs(w->seg2); v = *(FS u16 *)(SC0 + k * 2); if (file >= 0) v *= tv[j].w;
        if (!v) continue;
        for (i = n; i > 0 && sc[i - 1] < v; i--) if (i < want) sc[i] = sc[i - 1], id[i] = id[i - 1];
        if (i < want) { sc[i] = v; id[i] = k; if (n < want) n++; }
    }
    return n;
}
static void namepiles(struct win *w) {
    struct sorter *s = &w->u.s; struct pile p, q; struct dent d; u16 id[4]; u32 sc[4]; int i, j, k, n, dup; char full_[90];
    for (i = 0; i < s->npile; i++) {
        getpile(w, i, &p); n = topwords(w, i, -1, id, sc, 4); p.words[0] = 0; dup = 1;
        for (k = 0; k < n; k++) {
            getdent(w, id[k], &d); if (slen(p.words) + slen(d.w) < 39) { if (k) scat(p.words, ", "); scat(p.words, d.w); }
            if (dup) {
                for (j = 0; d.w[j] && j < 8; j++) p.name[j] = up(d.w[j]);
                p.name[j] = 0;
                for (j = dup = 0; j < i; j++) { getpile(w, j, &q); if (!icmp(q.name, p.name)) dup = 1; }
                fmt(full_, "%s%s", s->path, p.name); if (!dup && exists(full_) && !(dta[21] & 16)) dup = 1;
                if (!icmp(p.name, "CON") || !icmp(p.name, "AUX") || !icmp(p.name, "NUL") || !icmp(p.name, "PRN")) dup = 1;
            }
        }
        if (dup) fmt(p.name, "PILE%d", i + 1);
        putpile(w, i, &p);
    }
}
static int fappend(const char *p);
static void topicjob(struct win *w) {
    struct sorter *s = &w->u.s; int i, j, k, n = s->n, a, b, v, nt = 0; char t[14]; const char *q;
    memset(&T, 0, sizeof T); setfs(w->seg2); ffill(0, 0, 38912);
    for (q = stopw; *q; ) { for (k = 0; *q && *q != ' '; ) t[k++] = *q++; if (*q) q++; t[k] = 0; k = lookup(w, t); if (k >= 0) *(FS u16 *)(k * 16 + 12) = 0xFFFF; }
    for (i = 0; i < n; i++) { T.clus[i] = i; T.size[i] = 1; setpile(w, i, 254); }
    s->npile = 0; buildrows(w); yield();
    for (i = 0; i < n; i++) nt += T.text[i] = readdoc(w, i);
    scpy(s->note, "Weighing words"); w->dirty = 1; yield();
    for (i = 0; i < n; i++) if (T.text[i]) weigh(w, i, nt);
    setfs(simseg); ffill(0, 0, 40000);
    for (i = 1; i < n; i++) {
        if (!T.text[i]) continue;
        setfs(w->seg2); ffill(SC0, 0, NDICT * 2);
        setfs(w->seg3); fget(tv, i * NTERM * 4, sizeof tv); setfs(w->seg2);
        for (k = 0; k < NTERM; k++) if (tv[k].w) *(FS u16 *)(SC0 + tv[k].id * 2) = tv[k].w;
        for (j = 0; j < i; j++) if (T.text[j]) {
            u32 d = 0; setfs(w->seg3); fget(tv, j * NTERM * 4, sizeof tv); setfs(w->seg2);
            for (k = 0; k < NTERM; k++) if (tv[k].w) d += (u32)tv[k].w * *(FS u16 *)(SC0 + tv[k].id * 2);
            d >>= 7; simset(i, j, d > 255 ? 255 : d);
        }
        fmt(s->note, "Comparing %d of %d", i + 1, n); w->dirty = 1; yield();
    }
    for (i = 0; i < n; i++) bestfor(i, n);
    for (;;) {                                /* join the two most alike piles, again and again */
        struct frec r1, r2;
        for (a = -1, v = ALIKE - 1, i = 0; i < n; i++) if (T.size[i] && T.bv[i] > v) v = T.bv[i], a = i;
        if (a < 0) break;
        b = T.bi[a]; if (b < a) k = a, a = b, b = k;
        for (k = 0; k < n; k++) if (T.size[k] && k != a && k != b)
            simset(a, k, (simget(a, k) * T.size[a] + simget(b, k) * T.size[b] + (T.size[a] + T.size[b]) / 2) / (T.size[a] + T.size[b]));
        T.size[a] += T.size[b]; T.size[b] = 0;
        for (k = 0; k < n; k++) if (T.clus[k] == b) T.clus[k] = a;
        for (k = 0; k < n; k++) if (T.size[k] && (k == a || T.bi[k] == a || T.bi[k] == b)) bestfor(k, n);
        getrec(w, a, &r1); getrec(w, b, &r2); fmt(s->note, "%s goes with %s", r2.name, r1.name);
#ifdef DBG
        { int h = fappend("C:\\DBG.LOG"); char z[80]; fmt(z, "%d %s\r\n", v, s->note); fwrite_(h, z, slen(z)); fclose_(h); }
#endif
        clustopiles(w); if (isfocused(w)) note(v, 256);
        for (k = 0; k < 14; k++) yield();
    }
    clustopiles(w); namepiles(w);
    dfree(simseg); simseg = 0; topicwin = 0;
    for (i = k = 0; i < n; i++) k += pileof(w, i) != 254;
    if (s->npile) fmt(s->note, "%d papers in %d pile%s", k, s->npile, s->npile == 1 ? "" : "s"); else scpy(s->note, "Nothing here seems related");
    s->state = 3; buildrows(w); if (isfocused(w)) snd(523, 6);
}
static int haspile(struct win *w, const char *n) { struct pile p; int i; for (i = 0; i < w->u.s.npile; i++) { getpile(w, i, &p); if (!icmp(p.name, n)) return i; } return -1; }
static void pilesgo(struct win *w) {
    struct sorter *s = &w->u.s; struct frec r; struct pile p; char nm[14]; int i, j, k;
    costop(w); s->state = 0; s->view = 1; s->sel = s->top = 0; s->npile = 0; s->rows = 0; w->zone = 0; s->h1 = s->h2 = 255;
    if (!s->n) { alert("Sorter", "This folder has no files to put in piles."); s->view = 0; return; }
    if (s->by == 0) {
        if (topicwin) { alert("Sorter", "Another window is already reading documents.\nTry again when it has finished."); s->view = 0; return; }
        if (!w->seg2) w->seg2 = dalloc(38912 / 16);
        if (!w->seg3) w->seg3 = dalloc(MAXF * NTERM * 4 / 16);
        simseg = dalloc(40000 / 16);
        if (!w->seg2 || !w->seg3 || !simseg) { dfree(simseg); dfree(w->seg2); dfree(w->seg3); simseg = w->seg2 = w->seg3 = 0; s->view = 0;
            alert("Sorter", "Not enough memory to read the documents.\nClose a window or two and try again."); return; }
        topicwin = w; if (!spawn(w, topicjob)) { costop(w); dfree(simseg); simseg = 0; topicwin = 0; s->view = 0; }
        return;
    }
    for (i = 0; i < s->n; i++) {
        getrec(w, i, &r); memset(nm, 0, 14);
        if (s->by == 2) fmt(nm, "%d", 1980 + (r.date >> 9));
        else { for (j = 0; r.name[j] && r.name[j] != '.'; j++); if (r.name[j]) for (k = 0, j++; r.name[j]; ) nm[k++] = r.name[j++]; if (!nm[0]) scpy(nm, "MISC"); }
        k = haspile(w, nm);
        if (k < 0 && s->npile < MAXP) { memset(&p, 0, 56); scpy(p.name, nm); k = s->npile++; putpile(w, k, &p); }
        if (k < 0) k = 254; else { getpile(w, k, &p); p.n++; putpile(w, k, &p); }
        setpile(w, i, k);
    }
    s->state = 3; fmt(s->note, "%d files in %d piles", s->n, s->npile); buildrows(w);
}
static void why(struct win *w) {              /* the reasons a paper is in its pile */
    struct sorter *s = &w->u.s; u8 a, b; u16 id[6]; u32 sc[6], tot = 0; struct pile p; struct frec r; struct dent d; int i, j, n; char *o = dtext;
    if (!s->rows) return;
    getrow(w, s->sel, &a, &b);
    if (a == 255) { if (b == 254) { alert("Why?", "Nothing else here was similar enough to these.\nThey stay exactly where they are."); return; }
        getpile(w, b, &p); fmt(dtext, "The %d files in %s have the most in common in:\n\n  %s\n\nPick one file and ask again to see its own reasons.", p.n, p.name, p.words); alert("Why?", dtext); return; }
    getrec(w, b, &r);
    if (a == 254) { fmt(dtext, "%s didn't share enough unusual words with\nanything else here, so it stays where it is.", r.name); alert("Why?", dtext); return; }
    getpile(w, a, &p); n = topwords(w, a, b, id, sc, 6);
    for (i = 0; i < n; i++) tot += sc[i];
    o = fmt(o, "%s is in %s because they share these words.\nWords that are rare elsewhere count for more.\n", r.name, p.name);
    for (i = 0; i < n; i++) { getdent(w, id[i], &d); o = fmt(o, "\n  %-12s ", d.w); for (j = sc[i] * 22 / sc[0]; j >= 0; j--) *o++ = 0xD6; *o = 0; }
    alert("Why?", dtext);
}
static void refreshfiles(void);
static int fappend(const char *p) { R.dx = (u32)p; if (dos(0x3D02)) return fcreate(p); { int h = (u16)R.ax; R.bx = h; R.cx = R.dx = 0; dos(0x4202); return h; } }
static void filethem(struct win *w) {
    struct sorter *s = &w->u.s; int i, j, h, moved = 0, kept = 0, made = 0, tot = 0; struct pile p; struct frec r; char a[90], b[90], l[32];
    if (s->co || !s->npile) return;
    for (i = 0; i < s->npile; i++) { getpile(w, i, &p); tot += p.n; }
    fmt(dtext, "Move %d files into %d folders inside\n%s ?\n\nNothing is deleted or overwritten, and\nUndo puts everything back.", tot, s->npile, s->path);
    if (!confirm("File them away", "&Move them")) return;
    fmt(a, "%sLANTERN.UND", s->path); h = fappend(a);
    if (h < 0) { alert("File them away", "This folder can't be written to,\nso nothing was moved."); return; }
    for (i = 0; i < s->npile; i++) {
        getpile(w, i, &p); fmt(a, "%s%s", s->path, p.name);
        if (exists(a)) { if (!(dta[21] & 16)) { kept += p.n; continue; } }
        else { if (!fmkdir(a)) { kept += p.n; continue; } made++; fmt(l, "+%s\r\n", p.name); fwrite_(h, l, slen(l)); }
        for (j = 0; j < s->n; j++) if (pileof(w, j) == i) {
            getrec(w, j, &r); fmt(a, "%s%s", s->path, r.name); fmt(b, "%s%s\\%s", s->path, p.name, r.name);
            if (exists(b) || !frename(a, b)) { kept++; continue; }
            moved++; fmt(l, "%s\\%s\r\n", p.name, r.name);
            if (fwrite_(h, l, slen(l)) != slen(l)) { frename(b, a); moved--; kept++; }      /* can't log it: put it back */
        }
    }
    fclose_(h); sortload(w); refreshfiles();
    if (kept) say("Moved %d. Left %d alone: a file by that name was already there.", moved, kept);
    else say("Moved %d files into %d folders. Press U in the sorter to undo.", moved, s->npile ? s->npile : made);
}
static void undo(struct win *w) {
    struct sorter *s = &w->u.s; char a[90], b[90], l[32]; int h, n = 0, got, i, e, back = 0, stuck = 0; u16 seg;
    fmt(a, "%sLANTERN.UND", s->path); if ((h = fopen_(a)) < 0) { say("There is nothing to undo here."); return; }
    if (!(seg = dalloc(2000))) { fclose_(h); alert("Undo", "Not enough memory. Close a window first."); return; }
    while (n < 31000 && (got = fread_(h, tbuf, 512)) > 0) { setfs(seg); fput(n, tbuf, got); n += got; }
    fclose_(h);
    for (e = n; e > 0; ) {                     /* last line first */
        setfs(seg); for (e--; e > 0 && (*(FS u8 *)e == 10 || *(FS u8 *)e == 13); e--);
        for (i = e; i > 0 && *(FS u8 *)(i - 1) != 10; i--);
        if (e - i + 1 > 30 || e < i) { e = i; continue; }
        memset(l, 0, 32); fget(l, i, e - i + 1); e = i;
        if (l[0] == '+') { fmt(a, "%s%s", s->path, l + 1); frmdir(a); continue; }
        for (i = 0; l[i] && l[i] != '\\'; i++);
        if (!l[i]) continue;
        fmt(a, "%s%s", s->path, l); fmt(b, "%s%s", s->path, l + i + 1);
        if (!exists(a)) continue;
        if (exists(b) || !frename(a, b)) stuck++; else back++;
    }
    dfree(seg); fmt(a, "%sLANTERN.UND", s->path); if (!stuck) fdelete(a);
    sortload(w); refreshfiles();
    if (stuck) say("Put back %d. Left %d in folders: a file by that name is here now.", back, stuck); else say("Put %d files back where they were.", back);
}
static void savelist(struct win *w) {
    struct sorter *s = &w->u.s; char a[90], l[80]; int h, i; struct frec r;
    fmt(a, "%sSORTED.TXT", s->path);
    if (exists(a)) { scpy(dtext, "SORTED.TXT is already in this folder.\nReplace it with the new list?"); if (!confirm("Save list", "&Replace")) return; }
    if ((h = fcreate(a)) < 0) { alert("Save list", "This folder can't be written to."); return; }
    fmt(l, "%s by %s\r\n\r\n", s->path, keyname[s->key]); fwrite_(h, l, slen(l));
    for (i = 0; i < s->n; i++) { getrec(w, s->ord[i], &r); fmt(l, "%-13s%10u  %d-%02d-%02d\r\n", r.name, r.size, 1980 + (r.date >> 9), r.date >> 5 & 15, r.date & 31); fwrite_(h, l, slen(l)); }
    fclose_(h); refreshfiles(); say("Saved the list as SORTED.TXT.");
}

/* ---- drawing ---- */
enum { B_SORT = 1, B_KEY, B_HOW, B_SPEED, B_PILES, B_BY, B_FILE, B_WHY, B_UNDO, B_LIST, B_BACK, B_RACE, B_OPEN, B_REN, B_NEW, B_DEL, B_COPY, B_SAVE, B_SAVEAS, B_SHAKE, B_AGAIN, B_MENU };
static void sortdraw(struct win *w) {
    struct sorter *s = &w->u.s; struct frec r; int i, y, y0, rows, n = s->n, a, fg, run = s->co != 0; char b[60]; u8 p, f; struct pile pl;
    btnstart();
    if (s->deck) { btn(B_SORT, run ? "&Stop" : "&Sort"); btn(B_RACE, "&Race!"); btn(B_HOW, (fmt(b, "&How: %s", algname[s->alg]), b)); }
    else if (s->view) {
        if (run) btn(B_BACK, "&Stop");
        else { btn(B_FILE, "&File them"); if (!s->by) btn(B_WHY, "&Why?"); btn(B_BY, (fmt(b, "&By: %s", pilename[s->by]), b)); btn(B_BACK, "Back &to list"); }
    } else {
        btn(B_SORT, run ? "&Stop" : "&Sort"); btn(B_KEY, (fmt(b, "&By: %s", keyname[s->key]), b)); btn(B_HOW, (fmt(b, "&How: %s", algname[s->alg]), b)); btn(B_PILES, "&Piles");
        if (!run) { if (s->sorted) btn(B_LIST, "Save &list"); if (s->mv) btn(B_UNDO, "&Undo"); }
    }
    if (!s->view) btn(B_SPEED, (fmt(b, "Sp&eed: %s", speedname[s->speed]), b));
    btnend(); y0 = w->btop; rows = ch - y0 - 2; if (rows < 1) rows = 1;
    fill(0, y0, cw, ch - y0, ' ', A(TEXT, PANEL));
    if (s->view) {
        keepvis(s->sel, &s->top, rows);
        for (i = 0; i < rows && s->top + i < s->rows; i++) {
            int on = s->top + i == s->sel && !run, bg = on ? (isfocused(w) && !w->zone ? ACC : ACCD) : PANEL;
            getrow(w, s->top + i, &p, &f); y = y0 + i; if (on) fill(0, y, cw, 1, ' ', A(TEXT, bg));
            if (p == 255) {
                if (f == 254) { str(0, y, run ? " Not in a pile yet" : " Left where they are", A(on ? BG : DIM, bg)); continue; }
                getpile(w, f, &pl); fg = TEAL + (f % 5 ? f % 5 : 0); fg = fg == RED ? ACC : fg;
                i = i; a = strf(1, y, A(on ? BG : fg, bg), "\xFE %s", pl.name); a = strf(a, y, A(on ? BG : DIM, bg), " (%d) %s", pl.n, pl.words);
            } else {
                getrec(w, f, &r); a = str(4, y, r.name, A(on ? BG : TEXT, bg));
                if (cw > 34) strf(18, y, A(on ? BG : DIM, bg), "%7u", r.size);
            }
        }
        strw(0, ch - 1, s->note, A(run ? ACC : TEAL, PANEL), cw);
        if (run && s->sub) hbar(cw - 12, ch - 1, 12, s->sub, n, TEAL, BTN);
        return;
    }
    if (s->deck) {                             /* columns, an eighth of a character fine */
        int cwid = cw / n, x0, k; if (cwid < 1) cwid = 1; x0 = (cw - cwid * n) / 2;
        for (i = 0; i < n; i++) {
            int v = (rankof(w, s->ord[i]) + 1) * rows * 8 / n; if (!v) v = 1;
            fg = i == s->h1 || i == s->h2 ? (s->state == 2 ? RED : ACC) : s->state == 3 ? GREEN : TEAL;
            for (y = rows - 1; y >= 0; y--, v -= 8) { k = v >= 8 ? 0xDB : v > 0 ? 0xCF + v : ' '; for (a = 0; a < cwid; a++) put(x0 + i * cwid + a, y0 + y, k, A(fg, PANEL)); }
        }
        if (s->state == 3) { fmt(b, s->place == 1 ? " First! " : " Place: %d ", s->place); str((cw - slen(b)) / 2, y0 + 1, b, A(BG, s->place == 1 ? ACC : TEAL)); }
    } else {
        u16 foc = run && s->h1 < n ? s->h1 : s->sel; int bw = cw - 26;
        if (run && foc >= s->top && foc < s->top + rows); else keepvis(foc, &s->top, rows);
        if (!n) str(1, y0 + 1, "No files in this folder.", A(DIM, PANEL));
        for (i = s->top; i < n && i < s->top + rows; i++) {
            int on = i == s->sel && !run, hot = i == s->h1 || i == s->h2, bg = on ? (isfocused(w) && !w->zone ? ACC : ACCD) : PANEL;
            y = y0 + i - s->top; getrec(w, s->ord[i], &r);
            fg = on ? BG : hot ? (s->state == 2 ? RED : ACC) : TEXT; if (on) fill(0, y, 25, 1, ' ', A(BG, bg));
            strw(1, y, r.name, A(fg, bg), 12);
            if (s->key == BY_DATE) strf(14, y, A(on ? BG : hot ? fg : DIM, bg), "%d-%02d-%02d", 1980 + (r.date >> 9), r.date >> 5 & 15, r.date & 31);
            else strf(14, y, A(on ? BG : hot ? fg : DIM, bg), "%10u", r.size);
            if (bw > 3) hbar(25, y, bw, r.rank + 1, n, hot ? fg : s->state == 3 ? GREEN : TEAL, PANEL);
        }
    }
    fill(0, ch - 2, cw, 1, ' ', 0 | A(DIM, PANEL));
    strw(0, ch - 2, algabout[s->alg], A(DIM, PANEL), cw);
    fmt(b, "%d %s   %u compares   %u moves", n, s->deck ? "cards" : n == 1 ? "file" : "files", s->cmps, s->moves);
    strw(0, ch - 1, b, A(s->state == 3 ? GREEN : run ? ACC : TEAL, PANEL), cw);
}
static void sorttick(struct win *w) {
    struct sorter *s = &w->u.s; int n, i; if (!s->co) return;
    n = s->view ? 2 : s->speed == 0 ? !(frameno % 6) : s->speed == 1 ? 1 : s->speed == 2 ? 6 : 80;
    i = s->co - 1; while (n-- && s->co) coresume(i);
    w->dirty = 1;
}
static u32 raceseed;
static void racego(void) {
    int i; raceplace = 0; raceseed = rng ^ ticks() * 7919UL;
    for (i = 0; i < MAXW; i++) if (wins[i].used && wins[i].ws == ws && wins[i].app == AP_SORT && wins[i].u.s.deck) {
        struct win *w = &wins[i]; rng = raceseed; w->u.s.place = 0; sortload(w); spawn(w, sortjob); }
}
