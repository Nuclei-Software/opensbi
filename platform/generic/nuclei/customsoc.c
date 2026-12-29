/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2023 Nuclei System Technology or its affiliates.
 *
 * Authors:
 *   Huaqi Fang <hqfang@nucleisys.com>
 */

#include <platform_override.h>
#include <sbi/riscv_asm.h>
#include <sbi_utils/fdt/fdt_helper.h>
#include <sbi_utils/fdt/fdt_fixup.h>
#include <sbi/riscv_io.h>
#include <sbi/sbi_console.h>

extern unsigned long clint_offset_quirk;
static const struct fdt_match nuclei_customsoc_match[] = {
	{ .compatible = "nuclei,customsoc" },
	{ .compatible = "nuclei,t0soc" },
	{ },
};

#define	NUCLEI_SYS_CACHE_BASE			0xf9c490000ULL
#define	NUCLEI_AOND_MISC_BASE			0xf9c100000ULL
#define	NUCLEI_SYSCACHE_LM_WAY_EN_MAX	0xffffu

static int nuclei_customsoc_final_init(bool cold_boot,
				   const struct fdt_match *match)
{
	if (cold_boot) { // Add cold boot initial steps
		u32 val, lm_way_en;

		/* Check if syscache is available */
		lm_way_en = readl((void*)(NUCLEI_SYS_CACHE_BASE + 0xd8));
		if (lm_way_en == NUCLEI_SYSCACHE_LM_WAY_EN_MAX) {
			sbi_printf("NUCLEI SYS Cache not enabled, Force Enable\n");
			writel(0x0, (void *)(NUCLEI_SYS_CACHE_BASE + 0xd8));
			lm_way_en = 0;
		}
		if (lm_way_en < NUCLEI_SYSCACHE_LM_WAY_EN_MAX) {
			/* config NC area 0x7C000000, 0x4000000 */
			writel(0xfc000000, (void*)(NUCLEI_SYS_CACHE_BASE + 0x608));
			writel(0x7c000005, (void*)(NUCLEI_SYS_CACHE_BASE + 0x408));
			/* enable syscache as last cache */
			val = readl((void*)(NUCLEI_SYS_CACHE_BASE + 0x10));
			val |= 0x1;
			writel(val, (void*)(NUCLEI_SYS_CACHE_BASE + 0x10));
		}
		/* enable cluster1/2 req sysrst */
		val = readl((void *)(0xf9c100000 + 0xc80));
		val |= (1 << 12) | (1 << 13);
		writel(val, (void *)(0xf9c100000 + 0xc80));
	}

	/* config hsm fab to device to avoid SoC address black holes */
	csr_write(mattri0_mask, 0xff0000000);
	csr_write(mattri0_base, 0xf80000003);

	// Check mcfg_info.tee to see whether tee present
	if (csr_read(0xfc2) & 0x1) {
		// Enable U-Mode to access all regions by setting spmpcfg0 and spmpaddr0
		csr_write(0x1a0, 0x1f);
		csr_write(0x1b0, 0xffffffff);
	}

	/* config base:0x7E000000, size:2MB to noncachable */
	csr_write(mattri1_mask, 0xffe00000);
	csr_write(mattri1_base, 0x7E000005);

	return 0;
}

static int nuclei_customsoc_early_init(bool cold_boot,
				   const struct fdt_match *match)
{
	/*
	* The NUCLEI CLINT address is not aligned to 0x10000 boundary, which would require
	* additional PMP entries to configure permissions for the CLINT region.
	* the clint_offset_quirk var to fixup this issue.
	*/
	clint_offset_quirk = 0x1000;

	/* switch mtime clk to aond_sys_clk 1MHZ, 20MHZ/(19+1)=1MHZ */
	writel(1, (void *)(NUCLEI_AOND_MISC_BASE + 0x104));
	writel(19, (void *)(NUCLEI_AOND_MISC_BASE + 0x108));
	writel(2, (void *)(NUCLEI_AOND_MISC_BASE + 0x110));

	return 0;
}

const struct platform_override nuclei_customsoc = {
	.match_table = nuclei_customsoc_match,
	.early_init = nuclei_customsoc_early_init,
	.final_init = nuclei_customsoc_final_init,
};
