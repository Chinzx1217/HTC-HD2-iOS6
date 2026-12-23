/*
 * Minimal QSD8250 proc_comm (apps<->modem RPC) for leo-touchdiag, enough to
 * configure a TLMM pin (function / direction / pull / drive) the way the apps
 * CPU cannot do by a direct register write on this SoC.
 *
 * Ported from cLK platform/msm_shared/proc_comm.c (msm_proc_comm) and the HTC
 * Leo Linux encoding (PCOM_GPIO_CFG, PCOM_RPC_GPIO_TLMM_CONFIG_EX = 0x25,
 * include/linux/mach-msm/msm-proc_comm.h). All waits are bounded so a modem
 * that never answers cannot hang the diagnostic.
 *
 * Registers (QSD8250): MSM_SHARED_BASE 0x00100000 (APP_* / MDM_* mailbox);
 * apps->modem doorbell MSM_CSR_BASE 0xAC100000 + 0x400 + 6*4 = 0xAC100418.
 */
#include <stdint.h>

#define SHARED      0x00100000u
#define APP_COMMAND (SHARED + 0x00u)
#define APP_STATUS  (SHARED + 0x04u)
#define APP_DATA1   (SHARED + 0x08u)
#define APP_DATA2   (SHARED + 0x0Cu)
#define MDM_STATUS  (SHARED + 0x14u)
#define A2M_INT6    (0xAC100000u + 0x400u + 6u * 4u)

#define PCOM_CMD_DONE 1u
#define PCOM_READY    1u
#define PCOM_CMD_FAIL 4u
#define PCOM_RPC_GPIO_TLMM_CONFIG_EX 0x25u

/* [msm-proc_comm.h] */
#define PCOM_GPIO_CFG(gpio, func, dir, pull, drvstr) \
	((((uint32_t)(gpio) & 0x3FFu) << 4) | ((uint32_t)(func) & 0xfu) | \
	 (((uint32_t)(dir) & 0x1u) << 14) | (((uint32_t)(pull) & 0x3u) << 15) | \
	 (((uint32_t)(drvstr) & 0xFu) << 17))
#define GPIO_INPUT 0u
#define GPIO_PULL_UP 3u
#define GPIO_8MA 3u

#define PCOM_READY_SPINS 2000000u
#define PCOM_DONE_SPINS  8000000u

static inline uint32_t prd(uint32_t a) { return *(volatile uint32_t *)a; }
static inline void pwr(uint32_t a, uint32_t v)
{
	*(volatile uint32_t *)a = v;
	__asm__ volatile("dsb" ::: "memory");
}

/* Returns 0 on success; <0 on timeout/fail. *out_status gets APP_STATUS. */
int leo_proc_comm(uint32_t cmd, uint32_t *d1, uint32_t *d2, uint32_t *out_status)
{
	uint32_t n = 0;
	if (out_status)
		*out_status = 0xffffffffu;
	while (prd(MDM_STATUS) != PCOM_READY)
		if (++n > PCOM_READY_SPINS)
			return -1;
	pwr(APP_COMMAND, cmd);
	if (d1)
		pwr(APP_DATA1, *d1);
	if (d2)
		pwr(APP_DATA2, *d2);
	pwr(A2M_INT6, 1);
	n = 0;
	while (prd(APP_COMMAND) != PCOM_CMD_DONE)
		if (++n > PCOM_DONE_SPINS)
			return -2;
	{
		uint32_t st = prd(APP_STATUS);
		if (out_status)
			*out_status = st;
		if (st == PCOM_CMD_FAIL)
			return -3;
	}
	if (d1)
		*d1 = prd(APP_DATA1);
	if (d2)
		*d2 = prd(APP_DATA2);
	return 0;
}

int leo_gpio_tlmm_config(uint32_t cfg, uint32_t *out_status)
{
	uint32_t config = cfg, disable = 0;
	return leo_proc_comm(PCOM_RPC_GPIO_TLMM_CONFIG_EX, &config, &disable, out_status);
}

/* Configure a GPIO as input with pull-up, 8 mA (what HTC Leo Linux does for the
 * Type2A touch attention line, GPIO 92). Returns the proc_comm result; *out_cfg
 * gets the encoded config word for display. */
int leo_gpio_input_pullup(uint32_t gpio, uint32_t *out_cfg, uint32_t *out_status)
{
	uint32_t cfg = PCOM_GPIO_CFG(gpio, 0, GPIO_INPUT, GPIO_PULL_UP, GPIO_8MA);
	if (out_cfg)
		*out_cfg = cfg;
	return leo_gpio_tlmm_config(cfg, out_status);
}
