/*
 * leo-touchdiag: bare-metal HTC HD2 touchscreen diagnostic (T0-T4).
 *
 * Proves, on the phone and independently of XNU/IOHID/SpringBoard:
 *   T0 power/reset sequence + controller detection (Type2A ID 0x55)
 *   T1 controller enable write (D0 00 01)
 *   T2 attention line (GPIO 92) going low on touch
 *   T3 raw 9-byte report packets (0x5A header)
 *   T4 decoded coordinates (dot drawn under the finger; raw min/max shown)
 *
 * It touches only: the 5 touch GPIOs, the I2C controller, the I2C clock
 * NS register, the GPT timer, and the inherited framebuffer. It writes no
 * storage. Every register and sequence is cited to an open source:
 *   [cLK]   cLK target/htcleo/platform.c (MDP+0x90008 = scanout base, RGB565
 *           480x800), platform/qsd8k/gpio_hw.h (GPIO banks),
 *           platform/qsd8k/include/platform/iomap.h (GPT 0xAC100000)
 *   [LTS]   HTC Leo Linux board-htcleo-ts.c (GPIOs, reset/detect/init, packet)
 *   [LH]    HTC Leo Linux board-htcleo.h (HTCLEO_GPIO_TS_* pin numbers)
 *   [LI2C]  HTC Leo Linux drivers/i2c/busses/i2c-msm.c (registers, transfer)
 *   [LCLK]  HTC Leo Linux clock-wince.c (QSD8X50 I2C_CLK: NS reg 0x64, 0xa00)
 *   [LTMR]  HTC Leo Linux timer.c (GPT: MATCH/COUNT/ENABLE/CLEAR, 32768 Hz)
 *   [DTS]   mainline qcom-qsd8250.dtsi (i2c@a9900000)
 * Linux sources: tytung/android_kernel_htcleo-2.6.32, branch kitkat.
 */
#include <stdint.h>
#include "touchproto.h"

#define DIAG_VERSION "1"

/* ---- MMIO ---------------------------------------------------------------- */
static inline uint32_t rd(uint32_t a) { return *(volatile uint32_t *)a; }
static inline void wr(uint32_t a, uint32_t v) { *(volatile uint32_t *)a = v; __asm__ volatile("dsb" ::: "memory"); }

#define MDP_BASE        0xAA200000u            /* [cLK] MSM_MDP_BASE1 */
#define MDP_DMA_P_CFG   (MDP_BASE + 0x90000u)  /* reported only */
#define MDP_DMA_P_SIZE  (MDP_BASE + 0x90004u)  /* reported only */
#define MDP_DMA_P_IBUF  (MDP_BASE + 0x90008u)  /* [cLK] fb_cfg.base */
#define MDP_DMA_P_STRIDE (MDP_BASE + 0x9000Cu) /* reported; used only if consistent */

#define GPT_BASE   0xAC100000u                 /* [cLK] MSM_GPT_BASE */
#define GPT_COUNT  (GPT_BASE + 0x04u)          /* [LTMR] TIMER_COUNT_VAL */
#define GPT_ENABLE (GPT_BASE + 0x08u)          /* [LTMR] TIMER_ENABLE, bit0 EN */
#define GPT_HZ     32768u                      /* [LTMR] GPT_HZ */

#define CLK_CTL_BASE 0xA8600000u               /* [LCLK] MSM_CLK_CTL_PHYS */
#define I2C_NS_REG   (CLK_CTL_BASE + 0x64u)    /* [LCLK] QSD8X50 I2C_CLK offset */

#define I2C_BASE   0xA9900000u                 /* [DTS] i2c@a9900000 */
#define I2C_WRITE_DATA (I2C_BASE + 0x00u)      /* [LI2C] */
#define I2C_CLK_CTL    (I2C_BASE + 0x04u)
#define I2C_STATUS     (I2C_BASE + 0x08u)
#define I2C_READ_DATA  (I2C_BASE + 0x0cu)
#define I2C_IF_SELECT  (I2C_BASE + 0x10u)
#define I2C_WD_ADDR_BYTE (1u << 8)
#define I2C_WD_LAST_BYTE (1u << 9)
#define I2C_ST_WR_FULL   (1u << 0)
#define I2C_ST_RD_FULL   (1u << 1)
#define I2C_ST_ERR_MASK  0xfcu
#define I2C_ST_BUS_ACTIVE (1u << 8)
#define I2C_ST_BUS_MASTER (1u << 9)
#define I2C_IF_SCL (1u << 8)
#define I2C_IF_SDA (1u << 9)
/* [LI2C] msm_i2c_probe formula: clk_ctl = (hs_div 3 << 8) | fs_div, fs_div =
 * (19.2 MHz / bus) / 2 - 3. Leo Linux runs the bus at 400 kHz; this diagnostic
 * deliberately uses the slower 100 kHz: (19.2e6 / 100e3) / 2 - 3 = 93 -> 0x35d. */
#define I2C_CLK_CTL_100K 0x35du

/* [LH] HTCLEO_GPIO_TS_* */
#define PIN_TS_POWER 160u
#define PIN_TS_IRQ    92u
#define PIN_TS_SEL   108u
#define PIN_TS_MULT   82u
#define PIN_H2W_CLK   27u

/* ---- entry record (filled by entry.S) ------------------------------------ */
struct diag_entry_regs { uint32_t r0, r1, r2, sctlr, cpsr, load; };
struct diag_entry_regs diag_entry;
extern char _bss_end[];
extern const char console_font[256 * 8];    /* GenericBooter consolefont.c */
int leo_gpio_input_pullup(uint32_t gpio, uint32_t *out_cfg, uint32_t *out_status);
static int pcom_irq_result; static uint32_t pcom_irq_cfg, pcom_irq_status;
static uint32_t irq92_high_samples;

/* ---- time ---------------------------------------------------------------- */
static int gpt_ok;
static uint32_t loops_per_100us = 5000;      /* replaced by calibration; generous default */

static void spin(uint32_t n) { while (n--) __asm__ volatile("nop"); }
static uint32_t ticks(void) { return rd(GPT_COUNT); }

static void udelay(uint32_t us)
{
	if (gpt_ok && us >= 100) {
		uint32_t start = ticks();
		uint32_t need = (uint32_t)(((uint64_t)us * GPT_HZ + 999999u) / 1000000u) + 1u;
		while (ticks() - start < need)
			;
		return;
	}
	spin((us * loops_per_100us + 99u) / 100u);  /* rounded up: never shorter */
}
static void mdelay(uint32_t ms) { udelay(ms * 1000u); }

static void timer_init(void)
{
	uint32_t a, b, n, t0;
	wr(GPT_ENABLE, 1u);              /* EN only: never clear-on-match */
	a = ticks();
	spin(200000);
	b = ticks();
	gpt_ok = (a != b);
	if (!gpt_ok)
		return;
	/* calibrate the spin loop against ~10 ms of GPT */
	t0 = ticks();
	while (ticks() == t0)
		;
	t0 = ticks();
	n = 0;
	while (ticks() - t0 < 328u) { spin(100); n += 100; }
	loops_per_100us = (n + 99u) / 100u;   /* 10 ms = 100 x 100 us, rounded up */
	if (loops_per_100us == 0)
		loops_per_100us = 1;
}
static uint32_t seconds(void) { return gpt_ok ? ticks() / GPT_HZ : 0; }

/* ---- GPIO ([cLK] gpio_hw.h) ------------------------------------------------ */
struct gpio_bank { uint32_t first, last, out, oe, in; };
static const struct gpio_bank banks[] = {
	{  0,  15, 0xA9000800u, 0xA9000820u, 0xA9000850u },
	{ 16,  42, 0xA9100C00u, 0xA9100C08u, 0xA9100C20u },
	{ 43,  67, 0xA9000804u, 0xA9000824u, 0xA9000854u },
	{ 68,  94, 0xA9000808u, 0xA9000828u, 0xA9000858u },
	{ 95, 103, 0xA900080Cu, 0xA900082Cu, 0xA900085Cu },
	{104, 121, 0xA9000810u, 0xA9000830u, 0xA9000860u },
	{122, 152, 0xA9000814u, 0xA9000834u, 0xA9000864u },
	{153, 164, 0xA9000818u, 0xA9000838u, 0xA9000868u },
};
static const struct gpio_bank *bank_of(uint32_t pin)
{
	uint32_t i;
	for (i = 0; i < sizeof(banks) / sizeof(banks[0]); i++)
		if (pin >= banks[i].first && pin <= banks[i].last)
			return &banks[i];
	return 0;
}
static void gpio_set(uint32_t pin, int v)
{
	const struct gpio_bank *b = bank_of(pin);
	uint32_t bit = 1u << (pin - b->first), o = rd(b->out);
	wr(b->out, v ? (o | bit) : (o & ~bit));
}
static void gpio_output(uint32_t pin, int v)
{
	const struct gpio_bank *b = bank_of(pin);
	gpio_set(pin, v);
	wr(b->oe, rd(b->oe) | (1u << (pin - b->first)));
}
static void gpio_input(uint32_t pin)
{
	const struct gpio_bank *b = bank_of(pin);
	wr(b->oe, rd(b->oe) & ~(1u << (pin - b->first)));
}
static int gpio_get(uint32_t pin)
{
	const struct gpio_bank *b = bank_of(pin);
	return (rd(b->in) >> (pin - b->first)) & 1u;
}

/* ---- framebuffer ---------------------------------------------------------- */
#define FB_W 480u
#define FB_H 800u
static uint8_t *fb;
static uint32_t fb_stride, fb_bpp;

static void put_px(uint32_t x, uint32_t y, uint32_t rgb)
{
	uint8_t *p;
	if (x >= FB_W || y >= FB_H)
		return;
	p = fb + y * fb_stride + x * fb_bpp;
	if (fb_bpp == 2) {
		*(volatile uint16_t *)p = (uint16_t)(((rgb >> 8) & 0xF800u) | ((rgb >> 5) & 0x07E0u) | ((rgb >> 3) & 0x1Fu));
	} else if (fb_bpp == 4) {
		*(volatile uint32_t *)p = rgb;
	} else {
		p[0] = (uint8_t)rgb; p[1] = (uint8_t)(rgb >> 8); p[2] = (uint8_t)(rgb >> 16);
	}
}
static void fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t rgb)
{
	uint32_t i, j;
	for (j = y; j < y + h && j < FB_H; j++)
		for (i = x; i < x + w && i < FB_W; i++)
			put_px(i, j, rgb);
}

#define WHITE 0xFFFFFFu
#define BLACK 0x000000u
#define GREEN 0x00FF00u
#define RED   0xFF0000u
#define CYAN  0x00FFFFu
#define YELLOW 0xFFFF00u
#define MAGENTA 0xFF00FFu
#define GREY  0x808080u
#define CELL 16u                 /* 8x8 glyphs drawn at 2x */
#define COLS (FB_W / CELL)       /* 30 */

static void put_char(uint32_t col, uint32_t row, char c, uint32_t fg)
{
	uint32_t r, k, x0 = col * CELL, y0 = row * CELL;
	const char *g = &console_font[(uint8_t)c * 8u];
	for (r = 0; r < 8; r++)
		for (k = 0; k < 8; k++) {
			uint32_t on = ((uint8_t)g[r] >> (7 - k)) & 1u;
			fill(x0 + k * 2, y0 + r * 2, 2, 2, on ? fg : BLACK);
		}
}

/* One text line: rendered from a buffer, padded with blanks to COLS. */
struct line { char s[COLS + 1]; uint32_t n; };
static void l_reset(struct line *l) { l->n = 0; l->s[0] = 0; }
static void l_str(struct line *l, const char *s) { while (*s && l->n < COLS) l->s[l->n++] = *s++; l->s[l->n] = 0; }
static void l_hex(struct line *l, uint32_t v, uint32_t digits)
{
	static const char hx[] = "0123456789ABCDEF";
	while (digits--) {
		if (l->n < COLS) l->s[l->n++] = hx[(v >> (digits * 4)) & 15u];
	}
	l->s[l->n] = 0;
}
static void l_dec(struct line *l, uint32_t v)
{
	char t[11]; int i = 0;
	do { t[i++] = (char)('0' + v % 10u); v /= 10u; } while (v && i < 10);
	while (i--) if (l->n < COLS) l->s[l->n++] = t[i];
	l->s[l->n] = 0;
}
/* Rows already on screen: only changed cells are redrawn. With caches off
 * every pixel store is slow, so a full redraw would starve the touch loop. */
#define ROWS (FB_H / CELL)
static char shown[ROWS][COLS];
static uint32_t shown_fg[ROWS][COLS];
static void l_show(const struct line *l, uint32_t row, uint32_t fg)
{
	uint32_t c;
	if (row >= ROWS)
		return;
	for (c = 0; c < COLS; c++) {
		char ch = c < l->n ? l->s[c] : ' ';
		if (shown[row][c] == ch && shown_fg[row][c] == fg)
			continue;
		put_char(c, row, ch, fg);
		shown[row][c] = ch;
		shown_fg[row][c] = fg;
	}
}
static void say(uint32_t row, uint32_t fg, const char *s)
{
	struct line l; l_reset(&l); l_str(&l, s); l_show(&l, row, fg);
}

/* ---- I2C (polled form of [LI2C] msm_i2c_xfer / msm_i2c_interrupt_locked) - */
struct i2c_msg { uint8_t addr; uint8_t rd; uint16_t len; uint8_t *buf; };
static struct {
	uint32_t last_status, last_if, errors, timeouts, busy, recovers;
} i2c;

#define I2C_OK 0
#define I2C_E_BUSY_START (-1)
#define I2C_E_STATUS (-2)
#define I2C_E_TIMEOUT (-3)
#define I2C_E_BUSY_END (-4)

static void i2c_write_delay(void)
{
	if (rd(I2C_IF_SELECT) & I2C_IF_SCL)
		return;
	udelay(6);
}
static int i2c_poll_notbusy(void)
{
	uint32_t n;
	for (n = 0; n < 200; n++) {
		if (!(rd(I2C_STATUS) & I2C_ST_BUS_ACTIVE))
			return 0;
		if (n > 100)
			mdelay(10);
	}
	return -1;
}
static void i2c_recover(void)
{
	uint32_t st = rd(I2C_STATUS);
	/* [LI2C] msm_i2c_recover_bus_busy: nothing to do on an idle controller */
	if (!(st & (I2C_ST_BUS_ACTIVE | I2C_ST_WR_FULL)))
		return;
	i2c.recovers++;
	if (st & I2C_ST_RD_FULL) {
		wr(I2C_WRITE_DATA, I2C_WD_LAST_BYTE);
		(void)rd(I2C_READ_DATA);
	} else if (st & I2C_ST_BUS_MASTER) {
		wr(I2C_WRITE_DATA, I2C_WD_LAST_BYTE | 0xffu);
	}
	udelay(10);
	(void)i2c_poll_notbusy();
}
static int i2c_xfer(struct i2c_msg *msgs, int num)
{
	struct i2c_msg *msg = msgs;
	int rem = num, pos = -1, cnt = msgs[0].len, need_flush = 0, flush_cnt = 0;
	int ret = I2C_OK;
	uint32_t start, spins = 0;

	if (i2c_poll_notbusy()) {
		i2c.busy++;
		i2c_recover();
		if (i2c_poll_notbusy())
			return I2C_E_BUSY_START;
	}
	start = ticks();
	for (;;) {
		uint32_t st = rd(I2C_STATUS);
		int not_done = 1;
		if (st & I2C_ST_ERR_MASK) {
			i2c.last_status = st; i2c.last_if = rd(I2C_IF_SELECT);
			ret = I2C_E_STATUS;
			break;
		}
		if (!(st & I2C_ST_WR_FULL)) {
			/* msm_i2c_fill_write_buffer */
			if (pos < 0) {
				uint32_t v = I2C_WD_ADDR_BYTE | ((uint32_t)msg->addr << 1);
				if (msg->rd) v |= 1u;
				if (rem == 1 && msg->len == 0) v |= I2C_WD_LAST_BYTE;
				i2c_write_delay();
				wr(I2C_WRITE_DATA, v);
				pos++;
			} else if (msg->rd || !cnt) {
				not_done = 0;
			} else {
				uint32_t v = msg->buf[pos];
				if (cnt == 1 && rem == 1) v |= I2C_WD_LAST_BYTE;
				i2c_write_delay();
				wr(I2C_WRITE_DATA, v);
				pos++; cnt--;
			}
		}
		if (st & I2C_ST_RD_FULL) {
			/* msm_i2c_read_buffer */
			if (msg->rd && pos >= 0 && cnt) {
				if (cnt == 1 && pos == 0) {
					need_flush = 1;
					wr(I2C_WRITE_DATA, I2C_WD_LAST_BYTE);
				} else if (cnt == 2) {
					wr(I2C_WRITE_DATA, I2C_WD_LAST_BYTE);
				}
				msg->buf[pos] = (uint8_t)rd(I2C_READ_DATA);
				cnt--; pos++;
			} else {
				if (flush_cnt & 1) wr(I2C_WRITE_DATA, I2C_WD_LAST_BYTE);
				(void)rd(I2C_READ_DATA);
				if (need_flush) need_flush = 0; else flush_cnt++;
			}
		}
		if (pos >= 0 && cnt == 0) {
			if (rem > 1) {
				rem--; msg++; pos = -1; cnt = msg->len;
			} else if (!not_done && !need_flush) {
				break;
			}
		}
		if ((gpt_ok && ticks() - start > GPT_HZ / 20u) || ++spins > 4000000u) {
			i2c.last_status = st; i2c.last_if = rd(I2C_IF_SELECT);
			ret = I2C_E_TIMEOUT;
			i2c.timeouts++;
			break;
		}
	}
	if (i2c_poll_notbusy() && ret == I2C_OK)
		ret = I2C_E_BUSY_END;
	if (ret == I2C_OK && !msgs[num - 1].rd) {
		/* Stricter than Linux, writes only: a NACK on the final written byte
		 * must not read as success. Reads end with a master NACK by design. */
		uint32_t st = rd(I2C_STATUS);
		if (st & I2C_ST_ERR_MASK) {
			i2c.last_status = st; i2c.last_if = rd(I2C_IF_SELECT);
			ret = I2C_E_STATUS;
		}
	}
	if (ret != I2C_OK) {
		i2c.errors++;
		i2c_recover();
	}
	return ret;
}

/* ---- ATAGs ---------------------------------------------------------------- */
#define ATAG_CORE    0x54410001u
#define ATAG_MEM     0x54410002u
#define ATAG_CMDLINE 0x54410009u

static uint32_t show_atags(uint32_t row)
{
	uint32_t p = diag_entry.r2, n = 0, mems = 0, cmd_shown = 0;
	struct line tags, l;
	if (p < 0x10000000u || p >= 0x40000000u || (p & 3u) || rd(p + 4) != ATAG_CORE) {
		l_reset(&l); l_str(&l, "ATAGS none/invalid at "); l_hex(&l, p, 8);
		l_show(&l, row++, YELLOW);
		return row;
	}
	l_reset(&tags); l_str(&tags, "TAGS");
	while (n < 32) {
		uint32_t size = rd(p), tag = rd(p + 4);
		if (size < 2 || size > 512 || tag == 0)
			break;
		l_str(&tags, " "); l_hex(&tags, tag & 0xFFFFu, 4);
		if (tag == ATAG_MEM && mems < 3) {
			l_reset(&l); l_str(&l, "MEM "); l_hex(&l, rd(p + 12), 8);
			l_str(&l, " +"); l_hex(&l, rd(p + 8), 8);
			l_show(&l, row++, WHITE);
			mems++;
		}
		if (tag == ATAG_CMDLINE && !cmd_shown) {
			cmd_shown = 1;
			const char *s = (const char *)(p + 8);
			uint32_t k;
			l_reset(&l); l_str(&l, "CMD:");
			for (k = 0; k < COLS - 4 && s[k]; k++) {
				char c = s[k];
				if (c < 32 || c > 126) c = '?';
				l.s[l.n++] = c; l.s[l.n] = 0;
			}
			l_show(&l, row++, WHITE);
		}
		p += size * 4u;
		n++;
	}
	if (!mems) say(row++, YELLOW, "MEM tag: none");
	l_show(&tags, row++, WHITE);
	return row;
}

/* ---- touch ----------------------------------------------------------------- */
static struct {
	uint32_t reset_cycles, off_loops, off_ok, power_loops, irq_wait_10ms, irq_went_low;
	uint32_t irq_idle;
	uint32_t ns_before, if_before, st_before;
	int detect, enable;           /* I2C result codes */
	uint32_t id_word;
	int type;                     /* 0 none, 3 = 2A, 1 = B8 seen, 2 = 68 seen */
} t0;
static struct {
	uint32_t low_samples, edges, irq_reads, poll_reads, ok, bad, err;
	uint32_t pok, pbad, perr;      /* fallback reads while GPIO 92 is high */
	uint32_t contacts_seen, raw_xmin, raw_xmax, raw_ymin, raw_ymax;
	uint8_t last[9];
	struct leo_ts_report rep;
	int last_err;
} t;

static void ts_reset(void)
{
	uint32_t n;
	/* [LTS] htcleo_reset_ts(); bounded where Linux loops forever */
	t0.power_loops = 0;
	t0.off_ok = 0;
	for (n = 0; n < 50; n++) {
		if (!gpio_get(PIN_TS_POWER)) { t0.off_ok = 1; break; }
		gpio_set(PIN_TS_SEL, 1);
		gpio_set(PIN_TS_POWER, 0);
		gpio_set(PIN_TS_MULT, 0);
		gpio_set(PIN_H2W_CLK, 0);
		mdelay(10);
	}
	t0.off_loops = n;
	if (t0.reset_cycles > 1)
		mdelay(100);                  /* retries: a real power-off period */
	gpio_set(PIN_TS_MULT, 1);
	gpio_set(PIN_H2W_CLK, 1);
	for (n = 0; !gpio_get(PIN_TS_POWER) && n < 1000; n++) {
		gpio_set(PIN_TS_POWER, 1);
		t0.power_loops++;
	}
	mdelay(20);
	t0.irq_went_low = 0;
	for (n = 0; n < 200; n++) {           /* up to 2 s */
		if (!gpio_get(PIN_TS_IRQ)) { t0.irq_went_low = 1; break; }
		mdelay(10);
	}
	t0.irq_wait_10ms = n;
	for (n = 0; gpio_get(PIN_TS_SEL) && n < 1000; n++)
		gpio_set(PIN_TS_SEL, 0);
	mdelay(300);
}

static int ts_detect(void)
{
	uint8_t id[4] = {0, 0, 0, 0}, reg = 0, bt = 0;
	struct i2c_msg m1 = { LEO_TS_ADDR_2A, 1, 4, id };
	int r = i2c_xfer(&m1, 1);
	t0.detect = r;
	t0.id_word = ((uint32_t)id[0] << 24) | ((uint32_t)id[1] << 16) | ((uint32_t)id[2] << 8) | id[3];
	if (r == I2C_OK && id[0] == LEO_TS_ID_MAGIC) {
		t0.type = 3;
		return 1;
	}
	/* [LTS] htcleo_detect_ts_type probes B8 and 68 with a register read.
	 * Linux supports only 2A; these probes only identify the panel type. */
	{
		struct i2c_msg m[2] = { { LEO_TS_ADDR_B8, 0, 1, &reg }, { LEO_TS_ADDR_B8, 1, 1, &bt } };
		if (i2c_xfer(m, 2) == I2C_OK) { t0.type = 1; return 0; }
	}
	{
		struct i2c_msg m[2] = { { LEO_TS_ADDR_68, 0, 1, &reg }, { LEO_TS_ADDR_68, 1, 1, &bt } };
		if (i2c_xfer(m, 2) == I2C_OK) { t0.type = 2; return 0; }
	}
	t0.type = 0;
	return 0;
}

static void draw_status(int final_stage)
{
	struct line l;
	uint32_t row = 12;
	(void)final_stage;

	l_reset(&l); l_str(&l, "T0 off="); l_dec(&l, t0.off_loops); l_str(&l, t0.off_ok ? "ok" : "NO");
	l_str(&l, " on="); l_dec(&l, t0.power_loops);
	if (t0.irq_went_low) { l_str(&l, " low@"); l_dec(&l, t0.irq_wait_10ms * 10u); l_str(&l, "ms"); }
	else l_str(&l, " low=NO");
	l_show(&l, row++, t0.irq_went_low && t0.off_ok ? GREEN : YELLOW);

	l_reset(&l); l_str(&l, "pre ns="); l_hex(&l, t0.ns_before, 8);
	l_str(&l, " st="); l_hex(&l, t0.st_before, 3);
	l_str(&l, " if="); l_hex(&l, t0.if_before, 3);
	l_show(&l, row++, WHITE);

	l_reset(&l); l_str(&l, "pre irq92="); l_dec(&l, t0.irq_idle);
	l_str(&l, " SCL="); l_dec(&l, (t0.if_before & I2C_IF_SCL) ? 1u : 0u);
	l_str(&l, " SDA="); l_dec(&l, (t0.if_before & I2C_IF_SDA) ? 1u : 0u);
	l_show(&l, row++, WHITE);

	l_reset(&l); l_str(&l, "T0 DETECT ");
	l_str(&l, t0.type == 3 ? "PASS 2A" : t0.type == 1 ? "FAIL B8" : t0.type == 2 ? "FAIL 68" : "FAIL");
	l_str(&l, " c="); l_dec(&l, t0.reset_cycles);
	l_show(&l, row++, t0.type == 3 ? GREEN : RED);

	l_reset(&l); l_str(&l, "   id="); l_hex(&l, t0.id_word, 8); l_str(&l, " r="); l_dec(&l, (uint32_t)-t0.detect);
	l_show(&l, row++, WHITE);

	l_reset(&l); l_str(&l, "T1 ENABLE ");
	l_str(&l, t0.type != 3 ? "SKIP" : t0.enable == I2C_OK ? "PASS" : "FAIL r=");
	if (t0.type == 3 && t0.enable != I2C_OK) l_dec(&l, (uint32_t)-t0.enable);
	l_show(&l, row++, t0.type == 3 && t0.enable == I2C_OK ? GREEN : RED);

	l_reset(&l); l_str(&l, "PCOM92 r="); l_dec(&l, (uint32_t)(-pcom_irq_result));
	l_str(&l, " cfg="); l_hex(&l, pcom_irq_cfg, 5); l_str(&l, " st="); l_hex(&l, pcom_irq_status, 8);
	l_show(&l, row++, pcom_irq_result == 0 ? GREEN : RED);
	l_reset(&l); l_str(&l, "T2 IRQ92 now="); l_dec(&l, (uint32_t)gpio_get(PIN_TS_IRQ));
	l_str(&l, " hi="); l_dec(&l, irq92_high_samples);
	l_str(&l, " edges="); l_dec(&l, t.edges);
	l_show(&l, row++, t.edges ? GREEN : WHITE);

	l_reset(&l); l_str(&l, "T3 irq ok="); l_dec(&l, t.ok);
	l_str(&l, " bad="); l_dec(&l, t.bad); l_str(&l, " err="); l_dec(&l, t.err);
	l_show(&l, row++, t.ok ? GREEN : WHITE);

	l_reset(&l); l_str(&l, "  poll ok="); l_dec(&l, t.pok);
	l_str(&l, " bad="); l_dec(&l, t.pbad); l_str(&l, " err="); l_dec(&l, t.perr);
	l_show(&l, row++, WHITE);

	l_reset(&l); l_str(&l, "  ");
	{ uint32_t i; for (i = 0; i < 9; i++) { l_str(&l, " "); l_hex(&l, t.last[i], 2); } }
	l_show(&l, row++, CYAN);

	l_reset(&l); l_str(&l, "T4 n="); l_dec(&l, t.rep.count);
	l_str(&l, " r"); l_dec(&l, t.rep.x[0]); l_str(&l, ","); l_dec(&l, t.rep.y[0]);
	l_str(&l, " px"); l_dec(&l, leo_ts_scale(t.rep.x[0], LEO_TS_X_MIN, LEO_TS_X_MAX, FB_W));
	l_str(&l, ","); l_dec(&l, leo_ts_scale(t.rep.y[0], LEO_TS_Y_MIN, LEO_TS_Y_MAX, FB_H));
	l_show(&l, row++, t.contacts_seen ? GREEN : WHITE);

	l_reset(&l); l_str(&l, "   2nd "); l_dec(&l, t.rep.x[1]); l_str(&l, ","); l_dec(&l, t.rep.y[1]);
	l_str(&l, " seen="); l_dec(&l, t.contacts_seen);
	l_show(&l, row++, WHITE);

	l_reset(&l); l_str(&l, "RAW X "); l_dec(&l, t.raw_xmin); l_str(&l, "-"); l_dec(&l, t.raw_xmax);
	l_str(&l, " Y "); l_dec(&l, t.raw_ymin); l_str(&l, "-"); l_dec(&l, t.raw_ymax);
	l_show(&l, row++, YELLOW);

	l_reset(&l); l_str(&l, "I2C e="); l_dec(&l, i2c.errors); l_str(&l, " to="); l_dec(&l, i2c.timeouts);
	l_str(&l, " st="); l_hex(&l, i2c.last_status, 3); l_str(&l, " if="); l_hex(&l, i2c.last_if, 3);
	l_show(&l, row++, WHITE);

	l_reset(&l); l_str(&l, "t="); l_dec(&l, seconds()); l_str(&l, "s  pull battery to exit");
	l_show(&l, row++, GREY);
}

static void plot(uint32_t n)
{
	uint32_t x = leo_ts_scale(t.rep.x[n], LEO_TS_X_MIN, LEO_TS_X_MAX, FB_W);
	uint32_t y = leo_ts_scale(t.rep.y[n], LEO_TS_Y_MIN, LEO_TS_Y_MAX, FB_H);
	fill(x > 3 ? x - 3 : 0, y > 3 ? y - 3 : 0, 7, 7, n ? MAGENTA : GREEN);
}

static void read_packet(int from_irq)
{
	uint8_t b[LEO_TS_PKT_BYTES];
	struct i2c_msg m = { LEO_TS_ADDR_2A, 1, LEO_TS_PKT_BYTES, b };
	uint32_t i;
	int r;
	if (from_irq) t.irq_reads++; else t.poll_reads++;
	r = i2c_xfer(&m, 1);
	if (r != I2C_OK) { if (from_irq) t.err++; else t.perr++; t.last_err = r; return; }
	for (i = 0; i < 9; i++) t.last[i] = b[i];
	if (!leo_ts_decode(b, &t.rep)) { if (from_irq) t.bad++; else t.pbad++; return; }
	if (from_irq) t.ok++; else t.pok++;
	for (i = 0; i < t.rep.count; i++) {
		uint32_t x = t.rep.x[i], y = t.rep.y[i];
		if (!t.contacts_seen) { t.raw_xmin = t.raw_xmax = x; t.raw_ymin = t.raw_ymax = y; }
		t.contacts_seen++;
		if (x < t.raw_xmin) t.raw_xmin = x;
		if (x > t.raw_xmax) t.raw_xmax = x;
		if (y < t.raw_ymin) t.raw_ymin = y;
		if (y > t.raw_ymax) t.raw_ymax = y;
		plot(i);
	}
}

/* ---- main ----------------------------------------------------------------- */
void diag_main(void)
{
	struct line l;
	uint32_t row = 0, cfg, size, stride, base, last_draw, last_poll, prev_irq, loops = 0;

	base = rd(MDP_DMA_P_IBUF);
	cfg = rd(MDP_DMA_P_CFG);
	size = rd(MDP_DMA_P_SIZE);
	stride = rd(MDP_DMA_P_STRIDE);
	/* Draw only into plausible RAM that does not overlap this image/stack:
	 * SMI below 0x04000000 or EBI1 0x11800000..0x30000000. Otherwise halt and
	 * leave the cLK screen as it is (that itself is the report). */
	if (!base || (base & 3u) ||
	    !(base <= 0x04000000u - FB_W * 4u * FB_H || (base >= 0x11800000u && base < 0x30000000u - FB_W * 4u * FB_H)) ||
	    (base < (uint32_t)_bss_end && base + FB_W * 4u * FB_H > 0x11808000u))
		for (;;) __asm__ volatile("wfi");
	fb = (uint8_t *)base;
	/* [cLK] contract: RGB565, 480x800, stride 480 px. Use the live stride only
	 * if it is a consistent 2/3/4 bytes-per-pixel value for 480 px. */
	fb_bpp = 2; fb_stride = FB_W * 2u;
	if ((stride & 0xFFFFu) == FB_W * 3u || (stride & 0xFFFFu) == FB_W * 4u) {
		fb_stride = stride & 0xFFFFu; fb_bpp = fb_stride / FB_W;
	}
	fill(0, 0, FB_W, FB_H, BLACK);

	timer_init();

	l_reset(&l); l_str(&l, "LEO TOUCHDIAG " DIAG_VERSION " GPT="); l_str(&l, gpt_ok ? "ok" : "DEAD");
	l_show(&l, row++, CYAN);
	l_reset(&l); l_str(&l, "r0="); l_hex(&l, diag_entry.r0, 2); l_str(&l, " r1="); l_hex(&l, diag_entry.r1, 4);
	l_str(&l, " r2="); l_hex(&l, diag_entry.r2, 8);
	l_show(&l, row++, WHITE);
	l_reset(&l); l_str(&l, "SCTLR="); l_hex(&l, diag_entry.sctlr, 8); l_str(&l, " PSR="); l_hex(&l, diag_entry.cpsr, 8);
	l_show(&l, row++, WHITE);
	l_reset(&l); l_str(&l, "load="); l_hex(&l, diag_entry.load, 8); l_str(&l, " lp="); l_dec(&l, loops_per_100us);
	l_show(&l, row++, WHITE);
	l_reset(&l); l_str(&l, "FB="); l_hex(&l, base, 8); l_str(&l, " str="); l_hex(&l, stride, 4);
	l_str(&l, " b"); l_dec(&l, fb_bpp);
	l_show(&l, row++, WHITE);
	l_reset(&l); l_str(&l, "DMAP cfg="); l_hex(&l, cfg, 8); l_str(&l, " sz="); l_hex(&l, size, 8);
	l_show(&l, row++, WHITE);
	row = show_atags(row);
	(void)row;

	/* T0: [LTS] htcleo_ts_probe GPIO setup, then reset; [LCLK]/[LI2C] I2C up. */
	gpio_output(PIN_TS_SEL, 1);
	gpio_output(PIN_TS_POWER, 0);
	gpio_output(PIN_TS_MULT, 0);
	gpio_output(PIN_H2W_CLK, 0);
	gpio_input(PIN_TS_IRQ);
	/* The attention line needs a pull-up the apps CPU can set only via the
	 * modem (TLMM). Without it GPIO 92 floats low, so we keep reading the
	 * controller ID instead of 0x5A touch packets. [HTC Leo Linux] */
	say(12, YELLOW, "step: proc_comm GPIO92 pull-up");
	pcom_irq_result = leo_gpio_input_pullup(PIN_TS_IRQ, &pcom_irq_cfg, &pcom_irq_status);
	mdelay(100);

	t0.irq_idle = (uint32_t)gpio_get(PIN_TS_IRQ);

	/* The I2C block may be unclocked (Linux disables its clock after every
	 * transfer): enable the clock before the first I2C register access. */
	say(12, YELLOW, "step: I2C clock on");
	t0.ns_before = rd(I2C_NS_REG);
	wr(I2C_NS_REG, (t0.ns_before & 0xfffff000u) | 0xa00u);
	udelay(10);
	say(12, YELLOW, "step: I2C first access");
	t0.st_before = rd(I2C_STATUS);
	t0.if_before = rd(I2C_IF_SELECT);
	if (t0.if_before & 1u)                 /* INTF_SELECT set = pins in GPIO mode */
		wr(I2C_IF_SELECT, 0);
	wr(I2C_CLK_CTL, I2C_CLK_CTL_100K);

	for (t0.reset_cycles = 1; t0.reset_cycles <= 3; t0.reset_cycles++) {
		struct line p;
		l_reset(&p); l_str(&p, "step: power/reset c="); l_dec(&p, t0.reset_cycles);
		l_show(&p, 12, YELLOW);
		ts_reset();
		say(12, YELLOW, "step: I2C ID read");
		if (ts_detect())
			break;
	}
	if (t0.reset_cycles > 3) t0.reset_cycles = 3;
	if (t0.type == 3) {
		uint8_t en[3] = {0xD0, 0x00, 0x01};          /* [LTS] htcleo_init_ts */
		struct i2c_msg m = { LEO_TS_ADDR_2A, 0, 3, en };
		t0.enable = i2c_xfer(&m, 1);
	} else {
		t0.enable = I2C_E_STATUS;
	}

	draw_status(0);
	last_draw = last_poll = ticks();
	prev_irq = (uint32_t)gpio_get(PIN_TS_IRQ);
	for (;;) {
		uint32_t now_irq = (uint32_t)gpio_get(PIN_TS_IRQ), now;
		if (!now_irq) t.low_samples++; else irq92_high_samples++;
		if (prev_irq && !now_irq) t.edges++;
		prev_irq = now_irq;
		if (t0.type == 3 && t0.enable == I2C_OK) {
			if (!now_irq) {
				read_packet(1);      /* [LTS] level-low attention, 2A intr_type 0 */
				last_poll = ticks();
			} else if (gpt_ok ? ticks() - last_poll > GPT_HZ / 2u : (loops & 511u) == 0) {
				read_packet(0);      /* fallback: proves packets even if GPIO 92 never moves */
				last_poll = ticks();
			}
		}
		now = ticks();
		if (now - last_draw > GPT_HZ / 8u || !gpt_ok) {
			draw_status(1);
			last_draw = now;
		}
		udelay(1000);
		loops++;
	}
}
