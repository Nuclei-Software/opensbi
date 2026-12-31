/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2019 Western Digital Corporation or its affiliates.
 * Modified to support Nuclei UART
 *
 * Authors:
 *   Anup Patel <anup.patel@wdc.com>
 */

#include <sbi/riscv_io.h>
#include <sbi/sbi_console.h>
#include <sbi_utils/serial/nuclei-uart.h>

/* clang-format off */

#define UART_REG_TXFIFO		0
#define UART_REG_RXFIFO		1
#define UART_REG_TXCTRL		2
#define UART_REG_RXCTRL		3
#define UART_REG_IE		4
#define UART_REG_IP		5
#define UART_REG_DIV		6
#define UART_REG_SETUP	7

#define UART_TXFIFO_FULL	(1U << 14)
#define UART_RXFIFO_EMPTY	(1U << 15)

#define UART_RXFIFO_DATA	0x000000ff
#define UART_TXCTRL_TXEN	0x1
#define UART_RXCTRL_RXEN	0x1

/* UART_SETUP: CFG_STOP_BIT[31:30]: 00=0.5, 01=1, 10=1.5, 11=2 */
#define UART_SETUP_BIT_LENGTH_MASK	(0x7 << 4)
#define UART_SETUP_STOP_SHIFT		30
#define UART_SETUP_STOP_MASK		(0x3 << UART_SETUP_STOP_SHIFT)
#define UART_SETUP_8N1			((0x3 << 4) | (0x1 << UART_SETUP_STOP_SHIFT))


/* clang-format on */

static volatile char *uart_base;
static u32 uart_in_freq;
static u32 uart_baudrate;

/**
 * Find minimum divisor divides in_freq to max_target_hz;
 *
 * f_baud = f_in / (div + 1) => div = (f_in / f_baud) - 1
 * The nearest integer solution requires rounding up as to not exceed max_target_hz.
 * div  = ceil(f_in / f_baud) - 1
 *	= floor((f_in - 1 + f_baud) / f_baud) - 1
 * This should not overflow as long as (f_in - 1 + f_baud) does not exceed
 * 2^32 - 1, which is unlikely since we represent frequencies in kHz.
 */
static inline unsigned int uart_min_clk_divisor(uint64_t in_freq,
						uint64_t max_target_hz)
{
	uint64_t quotient = (in_freq + max_target_hz - 1) / (max_target_hz);

	/* Avoid underflow */
	if (quotient == 0)
		return 0;
	else
		return quotient - 1;
}

static u32 get_reg(u32 num)
{
	return readl(uart_base + (num * 0x4));
}

static void set_reg(u32 num, u32 val)
{
	writel(val, uart_base + (num * 0x4));
}

static void nuclei_uart_putc(char ch)
{
	while (get_reg(UART_REG_IP) & UART_TXFIFO_FULL)
		;

	set_reg(UART_REG_TXFIFO, ch);
}

static int nuclei_uart_getc(void)
{
	if (get_reg(UART_REG_IP) & UART_RXFIFO_EMPTY)
		return -1;

	return get_reg(UART_REG_RXFIFO) & UART_RXFIFO_DATA;
}

static struct sbi_console_device nuclei_console = {
	.name = "nuclei_uart",
	.console_putc = nuclei_uart_putc,
	.console_getc = nuclei_uart_getc
};

int nuclei_uart_init(unsigned long base, u32 in_freq, u32 baudrate)
{
	u32 setup, v;

	uart_base     = (volatile char *)base;
	uart_in_freq  = in_freq;
	uart_baudrate = baudrate;

	/* Configure baudrate (integer divider BAUD_DIV[18:0], must not be 0/1) */
	if (in_freq && baudrate) {
		u32 div = uart_min_clk_divisor(in_freq, baudrate);

		if (div < 2)
			div = 2;
		set_reg(UART_REG_DIV, div & 0x7ffff);
	}

	/* Disable interrupts */
	set_reg(UART_REG_IE, 0);

	/* Enable TX, keep the other fields (e.g. TXCNT watermark) */
	v = get_reg(UART_REG_TXCTRL);
	v |= UART_TXCTRL_TXEN;
	set_reg(UART_REG_TXCTRL, v);

	/* Enable Rx, keep the other fields (e.g. RXCNT watermark) */
	v = get_reg(UART_REG_RXCTRL);
	v |= UART_RXCTRL_RXEN;
	set_reg(UART_REG_RXCTRL, v);

	/* Disable parity bit generation, bit_length 8bit, 1 stop bit */
	setup = get_reg(UART_REG_SETUP);
	setup &= ~(UART_SETUP_BIT_LENGTH_MASK | UART_SETUP_STOP_MASK);
	setup |= UART_SETUP_8N1;
	set_reg(UART_REG_SETUP, setup);

	sbi_console_set_device(&nuclei_console);

	return 0;
}
