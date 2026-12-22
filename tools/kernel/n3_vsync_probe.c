// SPDX-License-Identifier: GPL-2.0
/*
 * n3_vsync_probe: passive VSync/TE/config cadence kprobe for N3 fw 0900/29024.
 *
 * Registers three GPL-only kprobes on the exported VOP IRQ handlers
 * (lcdc_vop_irq_vsync_process, lcdc_vop_irq_te_in_process,
 * lcdc_vop_irq_config_process), records monotonic nanoseconds in a 256-entry
 * ring with a raw spinlock (PREEMPT_RT safe, no sleep/printk in the handler),
 * and exposes deltas at /proc/n3_vsync_probe. It never calls dji_display_*
 * mutators, never touches MMIO and never stays resident.
 */

#include <linux/module.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/kprobes.h>
#include <linux/ptrace.h>
#include <linux/spinlock.h>
#include <linux/seq_file.h>
#include <linux/proc_fs.h>
#include <linux/fs.h>
#include <linux/errno.h>
#include <linux/ktime.h>

#define N3_VSYNC_RING_SIZE 256U
#define N3_VSYNC_SOURCES 3U

#define N3_VSYNC_EXPECTED_VSYNC  0xffffffc010456c54UL
#define N3_VSYNC_EXPECTED_TE_IN  0xffffffc010451b80UL
#define N3_VSYNC_EXPECTED_CONFIG 0xffffffc01045b6bcUL

struct n3_vsync_event {
	u64 ts_ns;
	u8 source;
	u8 pad[7];
};

struct n3_vsync_slot {
	struct kprobe kp;
	u8 source;
};

static const char *const n3_vsync_names[N3_VSYNC_SOURCES] = {
	"vsync", "te_in", "config"
};

static const unsigned long n3_vsync_expected[N3_VSYNC_SOURCES] = {
	N3_VSYNC_EXPECTED_VSYNC,
	N3_VSYNC_EXPECTED_TE_IN,
	N3_VSYNC_EXPECTED_CONFIG,
};

static int n3_vsync_pre(struct kprobe *p, struct pt_regs *regs);

static struct n3_vsync_slot n3_vsync_slots[N3_VSYNC_SOURCES] = {
	{
		.kp = {
			.symbol_name = "lcdc_vop_irq_vsync_process",
			.pre_handler = n3_vsync_pre,
		},
		.source = 0,
	},
	{
		.kp = {
			.symbol_name = "lcdc_vop_irq_te_in_process",
			.pre_handler = n3_vsync_pre,
		},
		.source = 1,
	},
	{
		.kp = {
			.symbol_name = "lcdc_vop_irq_config_process",
			.pre_handler = n3_vsync_pre,
		},
		.source = 2,
	},
};

static struct n3_vsync_event n3_vsync_ring[N3_VSYNC_RING_SIZE];
static struct n3_vsync_event n3_vsync_snapshot[N3_VSYNC_RING_SIZE];
static DEFINE_RAW_SPINLOCK(n3_vsync_lock);
static unsigned int n3_vsync_head;
static u64 n3_vsync_total;
static struct proc_dir_entry *n3_vsync_proc;

static int n3_vsync_pre(struct kprobe *p, struct pt_regs *regs)
{
	struct n3_vsync_slot *slot = container_of(p, struct n3_vsync_slot, kp);
	struct n3_vsync_event *ev;
	unsigned long flags;
	u64 ts;

	(void)regs;
	ts = ktime_get_mono_fast_ns();
	raw_spin_lock_irqsave(&n3_vsync_lock, flags);
	ev = &n3_vsync_ring[n3_vsync_head];
	ev->ts_ns = ts;
	ev->source = slot->source;
	n3_vsync_head = (n3_vsync_head + 1U) & (N3_VSYNC_RING_SIZE - 1U);
	if (n3_vsync_total != (u64)-1)
		n3_vsync_total++;
	raw_spin_unlock_irqrestore(&n3_vsync_lock, flags);
	return 0;
}

static int n3_vsync_show(struct seq_file *m, void *v)
{
	unsigned long flags;
	unsigned int i;
	unsigned int head;
	unsigned int count;
	unsigned int start;
	u64 total;
	u64 last[N3_VSYNC_SOURCES] = { 0, 0, 0 };
	u64 last_vsync = 0;

	(void)v;
	raw_spin_lock_irqsave(&n3_vsync_lock, flags);
	head = n3_vsync_head;
	total = n3_vsync_total;
	for (i = 0; i < N3_VSYNC_RING_SIZE; i++)
		n3_vsync_snapshot[i] = n3_vsync_ring[i];
	raw_spin_unlock_irqrestore(&n3_vsync_lock, flags);

	count = total > N3_VSYNC_RING_SIZE ? N3_VSYNC_RING_SIZE : (unsigned int)total;
	start = total > N3_VSYNC_RING_SIZE ? head : 0;
	seq_printf(m, "n3_vsync_probe target=N3-0900-29024 sources=vsync,te_in,config events=%u total=%llu\n",
		   count, (unsigned long long)total);
	for (i = 0; i < count; i++) {
		const struct n3_vsync_event *ev =
			&n3_vsync_snapshot[(start + i) & (N3_VSYNC_RING_SIZE - 1U)];
		u64 delta = last[ev->source] ?
			ev->ts_ns - last[ev->source] : 0;
		s64 vsync_offset = (ev->source != 0 && last_vsync) ?
			(s64)(ev->ts_ns - last_vsync) : 0;

		if (ev->source == 0)
			last_vsync = ev->ts_ns;
		last[ev->source] = ev->ts_ns;
		seq_printf(m,
			   "src=%s ts_ns=%llu delta_ns=%llu vsync_offset_ns=%lld\n",
			   ev->source < N3_VSYNC_SOURCES ?
			   n3_vsync_names[ev->source] : "unknown",
			   (unsigned long long)ev->ts_ns,
			   (unsigned long long)delta,
			   (long long)vsync_offset);
	}
	return 0;
}

static int n3_vsync_open(struct inode *inode, struct file *file)
{
	(void)inode;
	return single_open(file, n3_vsync_show, NULL);
}

static const struct file_operations n3_vsync_fops = {
	.owner = THIS_MODULE,
	.open = n3_vsync_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = single_release,
};

static int __init n3_vsync_init(void)
{
	int ret = 0;
	int i;
	int registered = 0;

	for (i = 0; i < (int)N3_VSYNC_SOURCES; i++) {
		ret = register_kprobe(&n3_vsync_slots[i].kp);
		if (ret) {
			printk(KERN_INFO
			       "n3_vsync_probe: register_kprobe %s failed ret=%d\n",
			       n3_vsync_names[i], ret);
			goto fail;
		}
		if ((unsigned long)n3_vsync_slots[i].kp.addr !=
		    n3_vsync_expected[i]) {
			printk(KERN_INFO
			       "n3_vsync_probe: %s resolved=0x%lx expected=0x%lx MISMATCH\n",
			       n3_vsync_names[i],
			       (unsigned long)n3_vsync_slots[i].kp.addr,
			       n3_vsync_expected[i]);
			unregister_kprobe(&n3_vsync_slots[i].kp);
			ret = -EINVAL;
			goto fail;
		}
		registered++;
		printk(KERN_INFO
		       "n3_vsync_probe: kprobe=%s resolved=0x%lx match=1\n",
		       n3_vsync_names[i],
		       (unsigned long)n3_vsync_slots[i].kp.addr);
	}
	n3_vsync_proc = proc_create("n3_vsync_probe", 0444, NULL, &n3_vsync_fops);
	if (!n3_vsync_proc) {
		ret = -ENOMEM;
		goto fail;
	}
	printk(KERN_INFO
	       "n3_vsync_probe: loaded proc=/proc/n3_vsync_probe read_only=1\n");
	return 0;

fail:
	while (registered > 0) {
		registered--;
		unregister_kprobe(&n3_vsync_slots[registered].kp);
	}
	return ret;
}

static void __exit n3_vsync_exit(void)
{
	int i;

	proc_remove(n3_vsync_proc);
	for (i = 0; i < (int)N3_VSYNC_SOURCES; i++)
		unregister_kprobe(&n3_vsync_slots[i].kp);
	printk(KERN_INFO "n3_vsync_probe: unloaded\n");
}

module_init(n3_vsync_init);
module_exit(n3_vsync_exit);

MODULE_LICENSE("GPL v2");
MODULE_DESCRIPTION("OpenDJI N3 passive VOP VSync/TE/config cadence kprobe");
