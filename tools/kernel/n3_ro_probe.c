// SPDX-License-Identifier: GPL-2.0
/*
 * n3_ro_probe: one-shot, read-only diagnostic module for N3 (e3t_zv300)
 * fw 01.00.0900 / build 29024, prepared for the SD-OS bring-up gates.
 *
 * The module is intentionally bounded and never stays resident: init logs a
 * fixed set of read-only observations and returns -ECANCELED so insmod reports
 * "Operation canceled" and the module is freed again.
 *
 * What it reads (read-only):
 *   - Blocker #1: resolves dji_save_tuning via a transient GPL-only kprobe,
 *     unregisters the probe immediately, then reads sdhci_dji_ops+0xC8 with
 *     probe_kernel_read() and compares it with the resolved callback. KASLR is
 *     not compiled into the target kernel, so the resolved address must equal
 *     the N3 0900 baseline before the field is read.
 *   - Blocker #4: reads dmac0 CH_EN (0xf8110018), dmac1 CH_EN (0xf8111018) and
 *     ddr_trace trace_ctrl (0xf5f0f000) through a small, fixed ioremap window.
 *     DMA registers are read only when pm_runtime_get_if_in_use() confirms the
 *     controller is active; a suspended controller is reported as
 *     SKIPPED_GATED and is never touched. ddr_trace has runtime PM unsupported
 *     in the stock kernel and is read only when its driver is bound, matching
 *     stock_transition.sh's unconditional ctrl read.
 *   - Display/VISUB/MCTF clock gating: inspects the existing LCDC and MCTF2
 *     clock handles (of_clk_get_by_name + __clk_is_enabled/clk_get_rate) and
 *     platform device runtime-PM state. It never enables, disables, gates or
 *     un-gates a clock or power domain, and never writes an MMIO register.
 *     Raw LCDC/VOP MMIO is intentionally not read because the repository has
 *     no validated safe VOP register map yet.
 *   - ramoops_probe and selinux_state addresses are logged from kallsyms so a
 *     later pstore/reboot check can cross-check the same baseline; no pstore
 *     or ramoops memory is read or modified here.
 *
 * The only kernel-memory write in this path is the transient kprobe
 * breakpoint patch/unpatch performed by register_kprobe/unregister_kprobe on
 * dji_save_tuning; no handler is invoked and no target function is called.
 */

#include <linux/module.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/kprobes.h>
#include <linux/ptrace.h>
#include <linux/uaccess.h>
#include <linux/io.h>
#include <asm/io.h>
#include <linux/of.h>
#include <linux/of_platform.h>
#include <linux/platform_device.h>
#include <linux/clk.h>
#include <linux/device.h>
#include <linux/pm.h>
#include <linux/pm_runtime.h>
#include <linux/err.h>
#include <linux/errno.h>

#include "n3_probe_baseline.h"

/* __clk_is_enabled() is exported GPL-only but not declared in <linux/clk.h>. */
extern bool __clk_is_enabled(struct clk *clk);

struct n3_mmio_probe {
	const char *name;
	const char *compatible;
	unsigned long phys;
	unsigned int size;
	unsigned int offset;
	u32 mask;
	bool require_runtime_active;
};

static const struct n3_mmio_probe n3_mmio_probes[] = {
	{
		.name = "dmac0_ch_en",
		.compatible = "snps,axi-dma",
		.phys = 0xf8110000UL,
		.size = 0x1000U,
		.offset = 0x18U,
		.mask = 0x0000000cU, /* wireless-mic pair, CH_EN bits 2+3 */
		.require_runtime_active = true,
	},
	{
		.name = "dmac1_ch_en",
		.compatible = "snps,axi-dma",
		.phys = 0xf8111000UL,
		.size = 0x1000U,
		.offset = 0x18U,
		.mask = 0x00000004U, /* SDR UART, CH_EN bit 2 */
		.require_runtime_active = true,
	},
	{
		.name = "ddr_trace_ctrl",
		.compatible = "dji,ddr-trace",
		.phys = 0xf5f0f000UL,
		.size = 0x1000U,
		.offset = 0x00U,
		.mask = 0x00000004U, /* active hardware DMA tracing bit */
		.require_runtime_active = false,
	},
};

struct n3_clock_probe {
	const char *group;
	const char *compatible;
	const char *child;
	const char *name;
};

static const struct n3_clock_probe n3_clock_probes[] = {
	{ "lcdc", "dji,lcdc", "vop_lcdc0", "pix_clk" },
	{ "lcdc", "dji,lcdc", "vop_lcdc0", "core_clk" },
	{ "lcdc", "dji,lcdc", "vop_lcdc0", "cfg_clk" },
	{ "lcdc", "dji,lcdc", "vop_lcdc0", "noc_clk" },
	{ "lcdc", "dji,lcdc", "vop_lcdc0", "noc_axi_clk" },
	{ "lcdc", "dji,lcdc", "vop_lcdc0", "noc_cfg_clk" },
	{ "lcdc", "dji,lcdc", "vop_lcdc0", "vo2ddr_aclk" },
	{ "lcdc", "dji,lcdc", "vop_lcdc0", "mem_clk" },
	{ "mctf", "dji,mctf2", NULL, "mctf_noc_mctf_axi_clk" },
	{ "mctf", "dji,mctf2", NULL, "mctf_noc_mctf_wrap_axi_clk" },
	{ "mctf", "dji,mctf2", NULL, "mctf_noc_mctf_cfg_clk" },
	{ "mctf", "dji,mctf2", NULL, "mctf_noc_mctf_wrap_cfg_clk" },
	{ "mctf", "dji,mctf2", NULL, "mctf_top_hclk" },
};

struct n3_device_probe {
	const char *name;
	const char *compatible;
	unsigned long phys;
};

static const struct n3_device_probe n3_device_probes[] = {
	{ "lcdc", "dji,lcdc", 0xf3480000UL },
	{ "mctf2", "dji,mctf2", 0xf3800000UL },
};

static int n3_kprobe_noop_pre(struct kprobe *p, struct pt_regs *regs)
{
	(void)p;
	(void)regs;
	return 0;
}

static struct kprobe n3_anchor_probe = {
	.symbol_name = "dji_save_tuning",
	.pre_handler = n3_kprobe_noop_pre,
};

static struct platform_device *n3_find_platform_device(const char *compatible,
						       unsigned long phys)
{
	struct device_node *np;
	struct platform_device *pdev;

	np = of_find_compatible_node(NULL, NULL, compatible);
	while (np) {
		pdev = of_find_device_by_node(np);
		if (pdev) {
			if (pdev->num_resources > 0 && pdev->resource &&
			    pdev->resource[0].start == phys)
				return pdev;
			put_device(&pdev->dev);
		}
		np = of_find_compatible_node(np, NULL, compatible);
	}
	return NULL;
}

static void n3_report_device(const struct n3_device_probe *probe)
{
	struct platform_device *pdev;
	struct device_node *np;
	int pd_dt = 0;

	np = of_find_compatible_node(NULL, NULL, probe->compatible);
	if (np && of_find_property(np, "power-domains", NULL))
		pd_dt = 1;

	pdev = n3_find_platform_device(probe->compatible, probe->phys);
	if (!pdev) {
		printk(KERN_INFO
		       "n3_ro_probe: device=%s phys=0x%08lx UNAVAILABLE power_domains_dt=%d\n",
		       probe->name, probe->phys, pd_dt);
		return;
	}

	printk(KERN_INFO
	       "n3_ro_probe: device=%s phys=0x%08lx pm_runtime_active=%d driver_bound=%d power_domains_dt=%d\n",
	       probe->name, probe->phys, pm_runtime_active(&pdev->dev) ? 1 : 0,
	       pdev->dev.driver ? 1 : 0, pd_dt);
	put_device(&pdev->dev);
}

static void n3_probe_clocks(void)
{
	size_t i;

	for (i = 0; i < ARRAY_SIZE(n3_clock_probes); i++) {
		const struct n3_clock_probe *probe = &n3_clock_probes[i];
		struct device_node *np;
		struct device_node *child = NULL;
		struct device_node *target;
		struct clk *clk;
		bool enabled;
		unsigned long rate;

		np = of_find_compatible_node(NULL, NULL, probe->compatible);
		if (!np) {
			printk(KERN_INFO
			       "n3_ro_probe: clock=%s/%s UNAVAILABLE_NO_NODE\n",
			       probe->group, probe->name);
			continue;
		}
		if (!probe->child) {
			target = np;
		} else {
			child = of_get_child_by_name(np, probe->child);
			if (!child) {
				printk(KERN_INFO
				       "n3_ro_probe: clock=%s/%s UNAVAILABLE_NO_CHILD\n",
				       probe->group, probe->name);
				continue;
			}
			target = child;
		}
		clk = of_clk_get_by_name(target, probe->name);
		if (IS_ERR(clk)) {
			printk(KERN_INFO
			       "n3_ro_probe: clock=%s/%s UNAVAILABLE err=%ld\n",
			       probe->group, probe->name, PTR_ERR(clk));
			continue;
		}
		enabled = __clk_is_enabled(clk);
		rate = clk_get_rate(clk);
		clk_put(clk);
		printk(KERN_INFO
		       "n3_ro_probe: clock=%s/%s enabled=%d rate=%lu\n",
		       probe->group, probe->name, enabled ? 1 : 0, rate);
	}
}

static void n3_probe_mmio(const struct n3_mmio_probe *probe)
{
	struct platform_device *pdev;
	void __iomem *base;
	u32 value;
	u32 bits;
	int active = -EINVAL;

	pdev = n3_find_platform_device(probe->compatible, probe->phys);
	if (!pdev) {
		printk(KERN_INFO
		       "n3_ro_probe: mmio=%s phys=0x%08lx UNAVAILABLE\n",
		       probe->name, probe->phys);
		return;
	}

	if (!pdev->dev.driver) {
		printk(KERN_INFO
		       "n3_ro_probe: mmio=%s phys=0x%08lx SKIPPED_UNBOUND\n",
		       probe->name, probe->phys);
		put_device(&pdev->dev);
		return;
	}

	if (probe->require_runtime_active) {
		active = pm_runtime_get_if_in_use(&pdev->dev);
		if (active <= 0) {
			printk(KERN_INFO
			       "n3_ro_probe: mmio=%s phys=0x%08lx SKIPPED_GATED get_if_in_use=%d pm_runtime_active=%d\n",
			       probe->name, probe->phys, active,
			       pm_runtime_active(&pdev->dev) ? 1 : 0);
			put_device(&pdev->dev);
			return;
		}
	}

	base = ioremap(probe->phys, probe->size);
	if (!base || IS_ERR(base)) {
		printk(KERN_INFO
		       "n3_ro_probe: mmio=%s phys=0x%08lx SKIPPED_IOREMAP_ERROR\n",
		       probe->name, probe->phys);
	} else {
		value = readl(base + probe->offset);
		bits = value & probe->mask;
		iounmap(base);
		printk(KERN_INFO
		       "n3_ro_probe: mmio=%s phys=0x%08lx offset=0x%x value=0x%08x mask=0x%08x bits=0x%08x\n",
		       probe->name, probe->phys, probe->offset,
		       value, probe->mask, bits);
	}

	if (probe->require_runtime_active)
		pm_runtime_put_noidle(&pdev->dev);
	put_device(&pdev->dev);
}

static void n3_probe_bl_ops(void)
{
	unsigned long anchor;
	u64 field = 0;
	long ret;

	anchor = 0;
	if (register_kprobe(&n3_anchor_probe) == 0) {
		anchor = (unsigned long)n3_anchor_probe.addr;
		unregister_kprobe(&n3_anchor_probe);
		printk(KERN_INFO
		       "n3_ro_probe: kprobe=dji_save_tuning resolved=0x%lx expected=0x%lx match=%d\n",
		       anchor, (unsigned long)N3_PROBE_DJI_SAVE_TUNING,
		       anchor == (unsigned long)N3_PROBE_DJI_SAVE_TUNING ? 1 : 0);
	} else {
		printk(KERN_INFO
		       "n3_ro_probe: kprobe=dji_save_tuning UNAVAILABLE\n");
	}

	if (anchor != (unsigned long)N3_PROBE_DJI_SAVE_TUNING) {
		printk(KERN_INFO
		       "n3_ro_probe: sdhci_dji_ops_c8=SKIPPED_ANCHOR_MISMATCH\n");
		return;
	}

	ret = probe_kernel_read(&field,
				(const void *)N3_PROBE_SDHCI_DJI_OPS_SAVE_TUNING_FIELD,
				sizeof(field));
	if (ret != 0) {
		printk(KERN_INFO
		       "n3_ro_probe: sdhci_dji_ops_c8=READ_ERROR err=%ld\n", ret);
		return;
	}

	printk(KERN_INFO
	       "n3_ro_probe: sdhci_dji_ops_c8=0x%016llx expected=0x%016llx state=%s\n",
	       (unsigned long long)field,
	       (unsigned long long)N3_PROBE_SDHCI_DJI_OPS_SAVE_TUNING_VALUE,
	       field == (u64)N3_PROBE_SDHCI_DJI_OPS_SAVE_TUNING_VALUE ?
	       "ARMED_MATCH" : (field == 0 ? "ALREADY_ZERO" : "UNEXPECTED"));
}

static int __init n3_ro_probe_init(void)
{
	size_t i;

	printk(KERN_INFO
	       "n3_ro_probe: init target=\"%s\" baseline=%s image_sha256=%s read_only=1\n",
	       N3_PROBE_TARGET, N3_PROBE_KERNEL_RELEASE,
	       N3_PROBE_IMAGE_SHA256);

	printk(KERN_INFO
	       "n3_ro_probe: baseline ramoops_probe=0x%lx selinux_state=0x%lx _text=0x%lx _etext=0x%lx\n",
	       (unsigned long)N3_PROBE_RAMOOPS_PROBE,
	       (unsigned long)N3_PROBE_SELINUX_STATE,
	       (unsigned long)N3_PROBE_TEXT_START,
	       (unsigned long)N3_PROBE_TEXT_END);

	n3_probe_bl_ops();

	for (i = 0; i < ARRAY_SIZE(n3_device_probes); i++)
		n3_report_device(&n3_device_probes[i]);

	n3_probe_clocks();

	for (i = 0; i < ARRAY_SIZE(n3_mmio_probes); i++)
		n3_probe_mmio(&n3_mmio_probes[i]);

	printk(KERN_INFO "n3_ro_probe: done read_only=1\n");
	return -ECANCELED;
}

static void __exit n3_ro_probe_exit(void)
{
}

module_init(n3_ro_probe_init);
module_exit(n3_ro_probe_exit);

MODULE_LICENSE("GPL v2");
MODULE_DESCRIPTION("OpenDJI N3 read-only SD-OS bring-up diagnostic probe");
