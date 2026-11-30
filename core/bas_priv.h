/* SPDX-License-Identifier: MIT */
/*
 * ebasic - internal definitions. The core is built as a single compilation
 * unit (basic.c includes the other .c files), so everything is static.
 */
#ifndef BAS_PRIV_H
#define BAS_PRIV_H

#include <stdint.h>
#include <stddef.h>
#include "basic.h"
#if BAS_GRAPHICS
#include "espux_gfx.h"
#endif

/* the version shown at startup, from git by tools/version.sh */
#ifdef BAS_VERSION_H
#include "bas_version.h"
#endif
#ifndef BAS_VERSION
#define BAS_VERSION "unknown"
#endif

/* only these are used from the libc */
#if __STDC_HOSTED__
#include <string.h>
#else
void *memcpy(void *d, const void *s, size_t n);
void *memmove(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n);
void *memchr(const void *s, int c, size_t n);
char *strchr(const char *s, int c);
char *strcpy(char *d, const char *s);
char *strncpy(char *d, const char *s, size_t n);
int strcmp(const char *a, const char *b);
int strncmp(const char *a, const char *b, size_t n);
int memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);
#endif

#if BAS_DOUBLE
typedef double num;
typedef uint64_t mant_t;
typedef int64_t smant_t;
#define NDIG     15          /* significant digits printed */
#define MANT_MAX 100000000000000000ULL
#define EXPCH    'D'
#else
typedef float num;
typedef uint32_t mant_t;
typedef int32_t smant_t;
#define NDIG     7
#define MANT_MAX 100000000UL
#define EXPCH    'E'
#endif

#define NOINLINE __attribute__((noinline))

/* errors unwind with setjmp/longjmp: GCC's builtins by default, which
 * need no libc, or the libc's ones (e.g. for clang on RISC-V)
 */
#if BAS_LIBC_SETJMP
#include <setjmp.h>
typedef jmp_buf bas_jmp;
#define SETJMP(b)  setjmp(b)
#define LONGJMP(b) longjmp(b, 1)
#else
typedef void *bas_jmp[5];
#define SETJMP(b)  __builtin_setjmp(b)
#define LONGJMP(b) __builtin_longjmp(b, 1)
#endif

/* value types. TF_REF marks a string read from a variable: it must be
 * copied when assigned to another one.
 */
enum { T_INT = 1, T_SNG, T_STR, V_FN = 8 };
#define TF_REF 0x10
#define TYPE(t) ((t) & 3)

struct sdesc { uint16_t len, off; };            /* offset in the arena */
union slot { num f; int32_t i; struct sdesc s; };
struct val { union slot v; uint8_t t; };

#define AL       sizeof(union slot)
#define ALIGN(x) (((x) + AL - 1) & ~(unsigned)(AL - 1))
#define NAMELEN  40                              /* significant characters */
#define MAXDIM   8
#define LINE_MAX 255                             /* typed and stored lines */
#define LMAX     65529                           /* highest line number */
#define FNAME_MAX 96                             /* file names and paths */
#define T_EXT    0xff                            /* extension, then 0x40 + index */

/* Keywords. The table is a single string where the last character of each
 * keyword is in lower case, or is '$'. Tokens are 0x80 + index.
 */

#if BAS_GRAPHICS
#define KW_GFX(X) \
	X(PSET, "PSEt") X(PRESET, "PRESEt") X(CIRCLE, "CIRCLe") \
	X(PAINT, "PAINt") X(DRAW, "DRAw") X(PALETTE, "PALETTe") \
	X(SCREEN, "SCREEn")
#define KW_GFXF(X) X(POINT, "POINt")
#else
#define KW_GFX(X)
#define KW_GFXF(X)
#endif

#define KEYWORDS(X) \
	X(END, "ENd") X(FOR, "FOr") X(NEXT, "NEXt") X(DATA, "DATa") \
	X(INPUT, "INPUt") X(DIM, "DIm") X(READ, "REAd") X(LET, "LEt") \
	X(GOTO, "GOTo") X(RUN, "RUn") X(IF, "If") X(RESTORE, "RESTORe") \
	X(GOSUB, "GOSUb") X(RETURN, "RETURn") X(REM, "REm") X(STOP, "STOp") \
	X(PRINT, "PRINt") X(CLEAR, "CLEAr") X(LIST, "LISt") X(NEW, "NEw") \
	X(ON, "On") X(DEF, "DEf") X(POKE, "POKe") X(CONT, "CONt") \
	X(CLS, "CLs") X(LOCATE, "LOCATe") X(COLOR, "COLOr") X(BEEP, "BEEp") \
	X(OPEN, "OPEn") X(CLOSE, "CLOSe") X(LOAD, "LOAd") X(SAVE, "SAVe") \
	X(MERGE, "MERGe") X(FILES, "FILEs") X(KILL, "KILl") X(NAME, "NAMe") \
	X(DELETE, "DELETe") X(RENUM, "RENUm") X(AUTO, "AUTo") X(EDIT, "EDIt") \
	X(TRON, "TROn") X(TROFF, "TROFf") X(SYSTEM, "SYSTEm") X(WHILE, "WHILe") \
	X(WEND, "WENd") X(SWAP, "SWAp") X(ERASE, "ERASe") \
	X(RANDOMIZE, "RANDOMIZe") X(ERROR, "ERROr") X(RESUME, "RESUMe") \
	X(DEFINT, "DEFINt") X(DEFSNG, "DEFSNg") X(DEFDBL, "DEFDBl") \
	X(DEFSTR, "DEFSTr") X(LINE, "LINe") X(WRITE, "WRITe") X(SLEEP, "SLEEp") \
	X(MIDS, "MID$") X(HELP, "HELp") X(BAUDRATE, "BAUDRATe")\
	X(CHARSET, "CHARSEt") X(KEY, "KEy") KW_GFX(X) \
	/* not statements */ \
	X(ELSE, "ELSe") X(THEN, "THEn") X(TO, "To") X(STEP, "STEp") \
	X(FN, "Fn") X(USING, "USINg") X(AS, "As") X(OUTPUT, "OUTPUt") \
	X(APPEND, "APPENd") X(SPC, "SPc") X(TAB, "TAb") \
	X(NOT, "NOt") X(AND, "ANd") X(OR, "Or") X(XOR, "XOr") X(EQV, "EQv") \
	X(IMP, "IMp") X(MOD, "MOd") \
	/* functions without arguments */ \
	X(INKEYS, "INKEY$") X(TIMER, "TIMEr") X(CSRLIN, "CSRLIn") \
	X(ERR, "ERr") X(ERL, "ERl") \
	/* functions of one numeric argument */ \
	X(ABS, "ABs") X(INTF, "INt") X(FIX, "FIx") X(SGN, "SGn") X(SQR, "SQr") \
	X(SIN, "SIn") X(COS, "COs") X(TAN, "TAn") X(ATN, "ATn") X(EXP, "EXp") \
	X(LOG, "LOg") X(RND, "RNd") X(CINT, "CINt") X(CSNG, "CSNg") \
	X(CDBL, "CDBl") X(FRE, "FRe") X(POS, "POs") X(PEEK, "PEEk") \
	X(EOF, "EOf") X(LOF, "LOf") X(CHRS, "CHR$") X(STRS, "STR$") \
	X(HEXS, "HEX$") X(OCTS, "OCT$") X(SPACES, "SPACE$") \
	/* other functions */ \
	X(LEN, "LEn") X(ASC, "ASc") X(VAL, "VAl") X(LEFTS, "LEFT$") \
	X(RIGHTS, "RIGHT$") X(INSTR, "INSTr") X(STRINGS, "STRING$") \
	X(INPUTS, "INPUT$") KW_GFXF(X)

#define X(id, s) T_##id,
enum { T_FIRST = 0x7f, KEYWORDS(X) T_LAST };
#undef X

/* GW-BASIC error numbers */
enum {
	E_NEXT = 1, E_SYNTAX, E_RETURN, E_DATA, E_FUNC, E_OV, E_MEM,
	E_LINE, E_SUBS, E_DUP, E_DIV0, E_DIRECT, E_TYPE, E_STRSP, E_STRLEN,
	E_COMPLEX, E_CONT, E_UNDEFN, E_NORESUME, E_RESUME,
	E_LBUF = 23, E_DEVTO = 24, E_FORNEXT = 26, E_WHILE = 29, E_WEND,
	E_FILENUM = 52, E_NOFILE, E_FMODE, E_FOPEN, E_IO = 57, E_EXISTS,
	E_DISKFULL = 61, E_PASTEND, E_FNAME = 64, E_DIRSTMT = 66, E_TOOMANY,
	E_NODEV, E_PERM = 70, E_PATHACC = 75, E_PATH, E_INUSE = 80,
};

/* control stack */
enum { CS_FOR = 1, CS_GOSUB, CS_WHILE };
struct cse {
	uint8_t type, vt;
	uint8_t *tp, *line;              /* where to go back */
	union slot *var, lim, step;      /* FOR */
};

struct bfile {
	void *h;
	uint8_t mode, col, pos, len;     /* mode 'I', 'O', 'A' */
	uint8_t utf;                     /* transliterated to/from UTF-8 */
	uint8_t buf[BAS_FBUF];
};

/* event trapping, ON TIMER(s) / HTTPD(port) / KEY(n) / PIN(n) GOSUB: the
 * events (KEY 1 to 20, 8 pins), their states (TIMER ON, OFF, STOP...)
 * and what each one has
 */
#define EV_KEYS 20
#define EV_PINS 8
enum { EV_TIMER, EV_HTTPD, EV_KEY, EV_PIN = EV_KEY + EV_KEYS, EV_N = EV_PIN + EV_PINS };
enum { EVS_OFF, EVS_ON, EVS_STOP };
struct bev {
	unsigned line;                   /* handler, 0 if none */
	uint8_t state;                   /* EVS_* */
	uint8_t pending;                 /* happened, its handler to run */
	uint8_t busy;                    /* its handler runs */
	int8_t pin;                      /* ON PIN: the pin */
};

/* terminal character sets, the interpreter's one being CP437 */
enum { CS_CP437, CS_LATIN1, CS_UTF8 };

/* keys returned by con_key() besides bytes */
enum { K_UP = 256, K_DOWN, K_RIGHT, K_LEFT, K_HOME, K_END, K_INS, K_DEL,
       K_F1 };   /* to K_F1 + 9: function keys without text */
/* a typed character whose CP437 code is that of a control key (e.g. the
 * card suits, 3 to 6) is returned with this flag, to tell it from ^C...
 */
#define K_GLYPH 0x200

struct bas {
	uint8_t *mem;                    /* arena */
	/* arena layout, as offsets:
	 * [program][simple vars][arrays] free [strings][direct line]
	 * 0        prog_end     arrs      arr_end  str_bot  str_top
	 */
	unsigned size, prog_end, arrs, arr_end, str_bot, str_top;
	uint8_t *tp, *line, *stmt;       /* text pointer, line, statement */
	uint8_t *dline;                  /* direct mode line record */
	uint8_t *data_line, *data_tp;    /* READ pointer, data_tp=NULL: search */
	uint8_t *cont_line, *cont_tp;    /* CONT */
	uint8_t *err_line, *err_stmt;    /* RESUME */
	unsigned onerr, erl;             /* ON ERROR GOTO line, ERL */
	unsigned lastnum;                /* last line stored */
	uint8_t *edit;                   /* line to show for editing */
	uint8_t err, in_err, data_in, sep, trace, running, quit, noprompt;
	uint8_t deftype[26];
	int sp, csp, depth;
	uint32_t seed;
	num last_rnd;
	struct val vs[BAS_VSTACK];
	struct cse cs[BAS_CSTACK];
	bas_jmp jb, rj;                  /* error recovery: REPL, run loop */
	const struct bas_ext *ext;       /* port extensions, after the core's */
	int next;
	/* output channel: 0 = console, n = file #n, -1 = B.tf */
	int och;
	/* console */
	struct bas_stream *con;
	uint8_t tty, cx, cy, cols, rows, ins, in_row, in_col;
	uint8_t top;     /* terminal rows above ours (taller than BAS_ROWS) */
	uint8_t tx, ty;                  /* terminal's cursor if ty != 0xff */
	uint8_t olen, ka_len, autoon, escp, inpart;
	uint8_t charset;                 /* CS_*: terminal's character set */
	uint8_t noclr;                   /* set up without clearing it */
	unsigned autonum, autoinc;
	unsigned long brk_ms;
	uint8_t obuf[64];                /* output buffer */
	uint8_t ka[16];                  /* keys typed while running */
	uint8_t pb[4], pb_len;           /* bytes read after an Esc, put back */
	const char *fx;                  /* rest of a function key's text */
	const char *hint;                /* port's line under the banner */
	struct bas_stream *ser;          /* serial line for XMODEM, or NULL */
	char fkey[10][16];               /* KEY n, "text" */
	uint8_t scr[BAS_ROWS * BAS_COLS];
	uint8_t cont[BAS_ROWS];          /* row continues the previous one */
	char lbuf[LINE_MAX + 1];         /* typed line */
	uint8_t cbuf[LINE_MAX + 1];      /* crunched line */
	struct bfile files[BAS_FILES ? BAS_FILES : 1];
	struct bfile tf;                 /* LOAD, SAVE */
	char cwd[FNAME_MAX];             /* CHDIR: "DEV:dir/sub", "" top */
	struct bev ev[EV_N];             /* ON ... GOSUB */
	uint8_t ev_any, ev_now;          /* one has a handler; poll at once */
	uint8_t ev_keys;                 /* a key has one */
	uint8_t ukey[EV_KEYS - 14];      /* KEY 15 to 20: the characters */
	unsigned long ev_ms;             /* last polled */
	unsigned long tm_next, tm_period;  /* ON TIMER, in ms */
#if BAS_GRAPHICS
	uint8_t *fb;                     /* framebuffer, NULL without */
	uint16_t gw, gh;                 /* its size */
	struct ux_fb gf;                 /* drawn by espux's lib/gfx.c */
	int lx, ly;                      /* last point */
	uint8_t gfg, gbg;                /* COLOR's, the default colors */
	uint32_t pal[1 << BAS_GFX_BPP];  /* 0xRRGGBB */
#endif
};

static struct bas B;

/* helpers used across modules */
static void err(int code) __attribute__((noreturn));
static void con_putc(int c);
static void con_flush(void);
static int  con_key(int timeout);
static void outc(int c);
/* extensions: the core's (XRECV...) then the port's, token 0xff, 0x40+i */
static const struct bas_ext *ext_at(int i);
static int ext_count(void);
static void outs(const char *s, int n);
static void out_nl(void);
static void expr(void);
static void stmt_loop(void);
static struct bfile *och_file(void);
static int  file_getc(struct bfile *f);
static void file_putc(struct bfile *f, int c);
static struct bfile *file_get(int n, int mode);
static num  file_func(int f, int n);
static void file_out(int n);
static void file_input(int line);
static void files_close(void);
static void st_load(int mode);
static void load_text_line(const char *s, int n);
static void do_line(const char *s, int exec);
static int  parse_item(const uint8_t **pp, int t, int stop);
static void line_start(void);
static void statement(int c);
static int  poll_break(void);
static void out_str(const char *s);
static void stop_run(void);
static void do_break(void);
static void con_cls(void);
#if BAS_GRAPHICS
static void gfx_flush(void);
static void gfx_cls(void);
static void gfx_palette_reset(void);
#define gfx_get(x, y) ux_gfx_get(&B.gf, x, y)   /* espux lib/gfx.c */
static void st_graphics(int c);
#else
#define gfx_flush()
#define gfx_cls()
#endif
static void con_locate(int r, int c);
static void ev_reset(void);
static int ev_ctl(int i);
static int ev_key_trapped(int n);
static void ev_keys(void);
static void ev_idle(void);
#if BAS_NET
static void net_httpd_write(const uint8_t *buf, int n);
static void net_httpd_end(void);
#endif
static void con_color(int f, int b);

static inline unsigned rd16(const uint8_t *p)
{
	return p[0] | (p[1] << 8);
}

static inline int is_digit(int c)
{
	return (unsigned)(c - '0') < 10;
}

static inline int is_alpha(int c)
{
	return (unsigned)(c - 'A') < 26;
}

static inline int is_alnum(int c)
{
	return is_alpha(c) || is_digit(c);
}

#endif
