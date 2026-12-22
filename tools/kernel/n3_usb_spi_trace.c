// SPDX-License-Identifier: GPL-2.0
/*
 * n3_usb_spi_trace: passive USB/SPI/GPIO/VSync kprobe observer for N3 0900/29024.
 *
 * Observes the internal radio URB traffic (2ca3:1020), the vendor SPI-slave
 * transfer/IRQ path, GPIO setter calls for pins 0/96/99 (cached descriptors,
 * pointer compare only), and dji_display_wait_vsync entry timestamps.  All
 * probes are passive: no target function is called, no USB/SPI/GPIO/display
 * state is changed, no MMIO or debugfs/sysfs write is performed.  Handlers
 * take only a raw spinlock and record scalar fields in a bounded ring
 * (PREEMPT_RT safe; no sleep/printk/alloc in handler). /proc/n3_usb_spi_trace
 * is read-only and the module is designed to be loaded briefly and removed.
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
#include <linux/usb.h>
#include <linux/gpio/consumer.h>

#define N3_TRACE_RING_SIZE 256U
#define N3_TRACE_GPIO_PINS 3U
#define N3_USB_VID 0x2ca3
#define N3_USB_PID 0x1020

enum n3_trace_src {
	N3_SRC_USB_SUBMIT = 0,
	N3_SRC_USB_GIVEBACK,
	N3_SRC_SPISLAVE_SYNC,
	N3_SRC_DW_SLAVE_IRQ,
	N3_SRC_VSYNC_WAIT,
	N3_SRC_GPIO_SET,
	N3_SRC_OPT_LOCAL,
	N3_SRC_MAX,
};

struct n3_trace_event {
	u64 ts_ns;
	u32 len;
	u32 actual;
	u32 flags;
	s32 status;
	u8 src;
	u8 ep;
	u8 dir;
	u8 type;
	u8 detail;
	u8 pad[3];
};

struct n3_trace_slot {
	struct kprobe kp;
	u8 src;
	u8 detail;
	u8 required;
	u8 registered;
	unsigned long expected;
};

static struct n3_trace_event n3_ring[N3_TRACE_RING_SIZE];
static struct n3_trace_event n3_snapshot[N3_TRACE_RING_SIZE];
static DEFINE_RAW_SPINLOCK(n3_lock);
static unsigned int n3_head;
static u64 n3_total;
static u64 n3_count[N3_SRC_MAX];
static struct proc_dir_entry *n3_proc;
static const unsigned int n3_gpio_pins[N3_TRACE_GPIO_PINS] = { 0, 96, 99 };
static struct gpio_desc *n3_gpio_desc[N3_TRACE_GPIO_PINS];

static void n3_record(u8 src, u8 ep, u8 dir, u8 type, u8 detail,
		      u32 len, u32 actual, u32 flags, s32 status)
{
	struct n3_trace_event *ev;
	unsigned long irqflags;
	u64 ts;

	ts = ktime_get_mono_fast_ns();
	raw_spin_lock_irqsave(&n3_lock, irqflags);
	ev = &n3_ring[n3_head];
	ev->ts_ns = ts;
	ev->len = len;
	ev->actual = actual;
	ev->flags = flags;
	ev->status = status;
	ev->src = src;
	ev->ep = ep;
	ev->dir = dir;
	ev->type = type;
	ev->detail = detail;
	n3_head = (n3_head + 1U) & (N3_TRACE_RING_SIZE - 1U);
	if (n3_total != (u64)-1)
		n3_total++;
	if (src < N3_SRC_MAX && n3_count[src] != (u64)-1)
		n3_count[src]++;
	raw_spin_unlock_irqrestore(&n3_lock, irqflags);
}

static bool n3_usb_target(const struct urb *urb)
{
	const struct usb_device *dev;

	if (!urb)
		return false;
	dev = urb->dev;
	if (!dev)
		return false;
	return le16_to_cpu(dev->descriptor.idVendor) == N3_USB_VID &&
	       le16_to_cpu(dev->descriptor.idProduct) == N3_USB_PID;
}

static int n3_usb_submit_pre(struct kprobe *p, struct pt_regs *regs)
{
	struct urb *urb = (struct urb *)regs->regs[0];
	unsigned int pipe;

	(void)p;
	if (!n3_usb_target(urb))
		return 0;
	pipe = urb->pipe;
	n3_record(N3_SRC_USB_SUBMIT, (u8)usb_pipeendpoint(pipe),
		  usb_pipein(pipe) ? 1U : 0U, (u8)usb_pipetype(pipe), 0,
		  urb->transfer_buffer_length, 0, urb->transfer_flags, 0);
	return 0;
}

static int n3_usb_giveback_pre(struct kprobe *p, struct pt_regs *regs)
{
	struct urb *urb = (struct urb *)regs->regs[1];
	int raw_status = (int)regs->regs[2];
	int status;
	unsigned int pipe;

	(void)p;
	if (!n3_usb_target(urb))
		return 0;
	pipe = urb->pipe;
	status = urb->unlinked ? urb->unlinked : raw_status;
	n3_record(N3_SRC_USB_GIVEBACK, (u8)usb_pipeendpoint(pipe),
		  usb_pipein(pipe) ? 1U : 0U, (u8)usb_pipetype(pipe), 0,
		  urb->transfer_buffer_length, urb->actual_length,
		  urb->transfer_flags, status);
	return 0;
}

static int n3_spislave_sync_pre(struct kprobe *p, struct pt_regs *regs)
{
	(void)p;
	n3_record(N3_SRC_SPISLAVE_SYNC, 0, 0, 0,
		  (u8)(regs->regs[1] & 0xffU), 0, 0, 0, 0);
	return 0;
}

static int n3_dw_slave_irq_pre(struct kprobe *p, struct pt_regs *regs)
{
	(void)p;
	n3_record(N3_SRC_DW_SLAVE_IRQ, 0, 0, 0, 0,
		  (u32)regs->regs[0], 0, 0, 0);
	return 0;
}

static int n3_vsync_wait_pre(struct kprobe *p, struct pt_regs *regs)
{
	(void)p;
	(void)regs;
	n3_record(N3_SRC_VSYNC_WAIT, 0, 0, 0, 0, 0, 0, 0, 0);
	return 0;
}

static int n3_gpio_set_pre(struct kprobe *p, struct pt_regs *regs)
{
	struct n3_trace_slot *slot = container_of(p, struct n3_trace_slot, kp);
	struct gpio_desc *desc = (struct gpio_desc *)regs->regs[0];
	unsigned int i;

	for (i = 0; i < N3_TRACE_GPIO_PINS; i++) {
		if (n3_gpio_desc[i] && desc == n3_gpio_desc[i]) {
			n3_record(N3_SRC_GPIO_SET, (u8)n3_gpio_pins[i],
				  0, 0, slot->detail, 0, 0, 0,
				  (s32)(int)regs->regs[1]);
			break;
		}
	}
	return 0;
}

static int n3_opt_local_pre(struct kprobe *p, struct pt_regs *regs)
{
	struct n3_trace_slot *slot = container_of(p, struct n3_trace_slot, kp);

	(void)regs;
	n3_record(slot->src, 0, 0, 0, slot->detail, 0, 0, 0, 0);
	return 0;
}

static struct n3_trace_slot n3_slots[] = {
	{
		.kp = { .symbol_name = "usb_submit_urb",
			.pre_handler = n3_usb_submit_pre },
		.src = N3_SRC_USB_SUBMIT, .required = 1,
		.expected = 0xffffffc010624bfcUL,
	},
	{
		.kp = { .symbol_name = "usb_hcd_giveback_urb",
			.pre_handler = n3_usb_giveback_pre },
		.src = N3_SRC_USB_GIVEBACK, .required = 1,
		.expected = 0xffffffc0106220b0UL,
	},
	{
		.kp = { .symbol_name = "spislave_sync_xfer",
			.pre_handler = n3_spislave_sync_pre },
		.src = N3_SRC_SPISLAVE_SYNC, .required = 1,
		.expected = 0xffffffc0105f9ea0UL,
	},
	{
		.kp = { .symbol_name = "dw_slave_irq",
			.pre_handler = n3_dw_slave_irq_pre },
		.src = N3_SRC_DW_SLAVE_IRQ, .required = 1,
		.expected = 0xffffffc0105fada0UL,
	},
	{
		.kp = { .symbol_name = "dji_display_wait_vsync",
			.pre_handler = n3_vsync_wait_pre },
		.src = N3_SRC_VSYNC_WAIT, .required = 1,
		.expected = 0xffffffc0104417f8UL,
	},
	{
		.kp = { .symbol_name = "gpiod_set_value_cansleep",
			.pre_handler = n3_gpio_set_pre },
		.src = N3_SRC_GPIO_SET, .detail = 0, .required = 1,
		.expected = 0xffffffc01040e480UL,
	},
	{
		.kp = { .symbol_name = "gpiod_set_value",
			.pre_handler = n3_gpio_set_pre },
		.src = N3_SRC_GPIO_SET, .detail = 1, .required = 1,
		.expected = 0xffffffc01040e620UL,
	},
	{
		.kp = { .symbol_name = "gpiod_set_raw_value_cansleep",
			.pre_handler = n3_gpio_set_pre },
		.src = N3_SRC_GPIO_SET, .detail = 2, .required = 1,
		.expected = 0xffffffc01040e6e0UL,
	},
	{
		.kp = { .symbol_name = "gpiod_set_raw_value",
			.pre_handler = n3_gpio_set_pre },
		.src = N3_SRC_GPIO_SET, .detail = 3, .required = 1,
		.expected = 0xffffffc01040ecfcUL,
	},
	/* Best-effort module-local candidates (no fixed address check). */
	{
		.kp = { .symbol_name = "dma_rx_done_irq_rear",
			.pre_handler = n3_opt_local_pre },
		.src = N3_SRC_OPT_LOCAL, .detail = 0, .required = 0,
	},
	{
		.kp = { .symbol_name = "spislave_nrf52810_irq",
			.pre_handler = n3_opt_local_pre },
		.src = N3_SRC_OPT_LOCAL, .detail = 1, .required = 0,
	},
	{
		.kp = { .symbol_name = "spislave_nrf52810_write",
			.pre_handler = n3_opt_local_pre },
		.src = N3_SRC_OPT_LOCAL, .detail = 2, .required = 0,
	},
	{
		.kp = { .symbol_name = "spislave_nrf52810_read",
			.pre_handler = n3_opt_local_pre },
		.src = N3_SRC_OPT_LOCAL, .detail = 3, .required = 0,
	},
	{
		.kp = { .symbol_name = "spislave_nrf52810_ioctl",
			.pre_handler = n3_opt_local_pre },
		.src = N3_SRC_OPT_LOCAL, .detail = 4, .required = 0,
	},
};

static const char *const n3_src_names[N3_SRC_MAX] = {
	"usb_submit", "usb_giveback", "spislave_sync", "dw_slave_irq",
	"vsync_wait", "gpio_set", "opt_local",
};

static int n3_trace_show(struct seq_file *m, void *v)
{
	unsigned long flags;
	unsigned int i, head, count, start;
	u64 total, counts[N3_SRC_MAX];
	int gpio_available = 0;

	(void)v;
	raw_spin_lock_irqsave(&n3_lock, flags);
	head = n3_head;
	total = n3_total;
	for (i = 0; i < N3_SRC_MAX; i++)
		counts[i] = n3_count[i];
	for (i = 0; i < N3_TRACE_RING_SIZE; i++)
		n3_snapshot[i] = n3_ring[i];
	raw_spin_unlock_irqrestore(&n3_lock, flags);
	for (i = 0; i < N3_TRACE_GPIO_PINS; i++)
		if (n3_gpio_desc[i])
			gpio_available++;

	count = total > N3_TRACE_RING_SIZE ? N3_TRACE_RING_SIZE : (unsigned int)total;
	start = total > N3_TRACE_RING_SIZE ? head : 0;
	seq_printf(m,
		   "n3_usb_spi_trace target=N3-0900-29024 filter_usb=2ca3:1020 events=%u total=%llu read_only=1 gpio_ready=%d\n",
		   count, (unsigned long long)total, gpio_available);
	seq_printf(m,
		   "counts usb_submit=%llu usb_giveback=%llu spislave_sync=%llu dw_slave_irq=%llu vsync_wait=%llu gpio_set=%llu opt_local=%llu\n",
		   (unsigned long long)counts[N3_SRC_USB_SUBMIT],
		   (unsigned long long)counts[N3_SRC_USB_GIVEBACK],
		   (unsigned long long)counts[N3_SRC_SPISLAVE_SYNC],
		   (unsigned long long)counts[N3_SRC_DW_SLAVE_IRQ],
		   (unsigned long long)counts[N3_SRC_VSYNC_WAIT],
		   (unsigned long long)counts[N3_SRC_GPIO_SET],
		   (unsigned long long)counts[N3_SRC_OPT_LOCAL]);
	for (i = 0; i < count; i++) {
		const struct n3_trace_event *ev =
			&n3_snapshot[(start + i) & (N3_TRACE_RING_SIZE - 1U)];
		seq_printf(m,
			   "src=%s ep=%u dir=%u type=%u detail=%u len=%u actual=%u flags=0x%08x status=%d ts_ns=%llu\n",
			   ev->src < N3_SRC_MAX ? n3_src_names[ev->src] : "unknown",
			   ev->ep, ev->dir, ev->type, ev->detail, ev->len,
			   ev->actual, ev->flags, ev->status,
			   (unsigned long long)ev->ts_ns);
	}
	return 0;
}

static int n3_trace_open(struct inode *inode, struct file *file)
{
	(void)inode;
	return single_open(file, n3_trace_show, NULL);
}

static const struct file_operations n3_trace_fops = {
	.owner = THIS_MODULE,
	.open = n3_trace_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = single_release,
};

static void n3_unregister_all(void)
{
	int i;

	for (i = 0; i < (int)ARRAY_SIZE(n3_slots); i++) {
		if (n3_slots[i].registered) {
			unregister_kprobe(&n3_slots[i].kp);
			n3_slots[i].registered = 0;
		}
	}
}

static int __init n3_trace_init(void)
{
	int i;
	int ret;

	for (i = 0; i < (int)N3_TRACE_GPIO_PINS; i++)
		n3_gpio_desc[i] = gpio_to_desc(n3_gpio_pins[i]);

	for (i = 0; i < (int)ARRAY_SIZE(n3_slots); i++) {
		struct n3_trace_slot *slot = &n3_slots[i];

		slot->registered = 0;
		ret = register_kprobe(&slot->kp);
		if (ret) {
			printk(KERN_INFO
			       "n3_usb_spi_trace: register_kprobe %s failed ret=%d required=%u\n",
			       slot->kp.symbol_name, ret, slot->required);
			if (slot->required) {
				n3_unregister_all();
				return ret;
			}
			continue;
		}
		if (slot->required && slot->expected &&
		    (unsigned long)slot->kp.addr != slot->expected) {
			printk(KERN_INFO
			       "n3_usb_spi_trace: %s resolved=0x%lx expected=0x%lx MISMATCH\n",
			       slot->kp.symbol_name,
			       (unsigned long)slot->kp.addr, slot->expected);
			unregister_kprobe(&slot->kp);
			n3_unregister_all();
			return -EINVAL;
		}
		slot->registered = 1;
		printk(KERN_INFO
		       "n3_usb_spi_trace: kprobe=%s resolved=0x%lx required=%u%s\n",
		       slot->kp.symbol_name, (unsigned long)slot->kp.addr,
		       slot->required,
		       slot->required ? " match=1" : " optional=1");
	}
	n3_proc = proc_create("n3_usb_spi_trace", 0444, NULL, &n3_trace_fops);
	if (!n3_proc) {
		n3_unregister_all();
		return -ENOMEM;
	}
	printk(KERN_INFO
	       "n3_usb_spi_trace: loaded proc=/proc/n3_usb_spi_trace read_only=1\n");
	return 0;
}

static void __exit n3_trace_exit(void)
{
	proc_remove(n3_proc);
	n3_unregister_all();
	printk(KERN_INFO "n3_usb_spi_trace: unloaded\n");
}

module_init(n3_trace_init);
module_exit(n3_trace_exit);

MODULE_LICENSE("GPL v2");
MODULE_DESCRIPTION("OpenDJI N3 passive USB/SPI/GPIO/VSync kprobe observer");
