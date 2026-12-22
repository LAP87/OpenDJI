// SPDX-License-Identifier: GPL-2.0
/*
 * n3_input_probe: read-only input_handler observer for N3 fw 0900/29024.
 *
 * Matches only the gpio_keys and omc_keys input devices, opens handles
 * without grabbing, leaves filter NULL so events are never consumed, and
 * records EV_KEY events in a bounded ring exposed at /proc/n3_input_probe.
 * It never calls input_inject_event/input_grab_device/input_event, never uses
 * uinput and never writes device state.
 */

#include <linux/module.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/input.h>
#include <linux/slab.h>
#include <linux/spinlock.h>
#include <linux/seq_file.h>
#include <linux/proc_fs.h>
#include <linux/fs.h>
#include <linux/errno.h>
#include <linux/ktime.h>
#include <linux/string.h>

#define N3_INPUT_RING_SIZE 256U
#define N3_INPUT_MAX_DEV 2U

struct n3_input_event {
	u64 ts_ns;
	u32 code;
	s32 value;
	u8 dev;
	u8 type;
	u8 pad[2];
};

static struct n3_input_event n3_input_ring[N3_INPUT_RING_SIZE];
static struct n3_input_event n3_input_snapshot[N3_INPUT_RING_SIZE];
static DEFINE_RAW_SPINLOCK(n3_input_lock);
static unsigned int n3_input_head;
static u64 n3_input_total;
static u64 n3_input_dev_events[N3_INPUT_MAX_DEV];
static unsigned int n3_input_connected;
static struct proc_dir_entry *n3_input_proc;

static int n3_input_dev_index(const struct input_dev *dev)
{
	if (!dev || !dev->name)
		return -1;
	if (strcmp(dev->name, "gpio_keys") == 0)
		return 0;
	if (strcmp(dev->name, "omc_keys") == 0)
		return 1;
	return -1;
}

static bool n3_input_match(struct input_handler *handler, struct input_dev *dev)
{
	(void)handler;
	return n3_input_dev_index(dev) >= 0;
}

static void n3_input_event_cb(struct input_handle *handle, unsigned int type,
			      unsigned int code, int value)
{
	struct n3_input_event *ev;
	unsigned long flags;
	int idx;

	if (type != EV_KEY)
		return;
	idx = n3_input_dev_index(handle->dev);
	if (idx < 0)
		return;
	raw_spin_lock_irqsave(&n3_input_lock, flags);
	ev = &n3_input_ring[n3_input_head];
	ev->ts_ns = ktime_get_mono_fast_ns();
	ev->code = code;
	ev->value = value;
	ev->dev = (u8)idx;
	ev->type = (u8)type;
	n3_input_head = (n3_input_head + 1U) & (N3_INPUT_RING_SIZE - 1U);
	if (n3_input_total != (u64)-1)
		n3_input_total++;
	if (idx < (int)N3_INPUT_MAX_DEV)
		n3_input_dev_events[idx]++;
	raw_spin_unlock_irqrestore(&n3_input_lock, flags);
}

static int n3_input_connect(struct input_handler *handler,
			    struct input_dev *dev,
			    const struct input_device_id *id)
{
	struct input_handle *handle;
	unsigned long flags;
	int error;

	(void)id;
	handle = kzalloc(sizeof(*handle), GFP_KERNEL);
	if (!handle)
		return -ENOMEM;
	handle->dev = dev;
	handle->handler = handler;
	handle->name = "n3_input_probe";
	error = input_register_handle(handle);
	if (error) {
		kfree(handle);
		return error;
	}
	error = input_open_device(handle);
	if (error) {
		input_unregister_handle(handle);
		kfree(handle);
		return error;
	}
	raw_spin_lock_irqsave(&n3_input_lock, flags);
	n3_input_connected++;
	raw_spin_unlock_irqrestore(&n3_input_lock, flags);
	return 0;
}

static void n3_input_disconnect(struct input_handle *handle)
{
	unsigned long flags;

	input_close_device(handle);
	input_unregister_handle(handle);
	kfree(handle);
	raw_spin_lock_irqsave(&n3_input_lock, flags);
	if (n3_input_connected > 0)
		n3_input_connected--;
	raw_spin_unlock_irqrestore(&n3_input_lock, flags);
}

/*
 * input_attach_handler() always walks handler->id_table before calling
 * .match(); a NULL id_table crashes at input_attach_handler+0x1c. Match all
 * EV_KEY devices generically, then let .match() restrict to the two N3 key
 * devices.
 */
static const struct input_device_id n3_input_ids[] = {
	{
		.flags = INPUT_DEVICE_ID_MATCH_EVBIT,
		.evbit = { BIT_MASK(EV_KEY) },
	},
	{ },
};

static struct input_handler n3_input_handler = {
	.name = "n3_input_probe",
	.event = n3_input_event_cb,
	.match = n3_input_match,
	.connect = n3_input_connect,
	.disconnect = n3_input_disconnect,
	.id_table = n3_input_ids,
};

static int n3_input_show(struct seq_file *m, void *v)
{
	unsigned long flags;
	unsigned int i;
	unsigned int head;
	unsigned int count;
	unsigned int start;
	u64 total;
	u64 dev_events[N3_INPUT_MAX_DEV];
	unsigned int connected;

	(void)v;
	raw_spin_lock_irqsave(&n3_input_lock, flags);
	head = n3_input_head;
	total = n3_input_total;
	connected = n3_input_connected;
	for (i = 0; i < N3_INPUT_MAX_DEV; i++)
		dev_events[i] = n3_input_dev_events[i];
	for (i = 0; i < N3_INPUT_RING_SIZE; i++)
		n3_input_snapshot[i] = n3_input_ring[i];
	raw_spin_unlock_irqrestore(&n3_input_lock, flags);

	count = total > N3_INPUT_RING_SIZE ? N3_INPUT_RING_SIZE : (unsigned int)total;
	start = total > N3_INPUT_RING_SIZE ? head : 0;
	seq_printf(m,
		   "n3_input_probe target=N3-0900-29024 connected=%u events=%u total=%llu gpio_keys=%llu omc_keys=%llu read_only=1\n",
		   connected, count, (unsigned long long)total,
		   (unsigned long long)dev_events[0],
		   (unsigned long long)dev_events[1]);
	for (i = 0; i < count; i++) {
		const struct n3_input_event *ev =
			&n3_input_snapshot[(start + i) & (N3_INPUT_RING_SIZE - 1U)];

		seq_printf(m,
			   "dev=%s type=%u code=%u value=%d ts_ns=%llu\n",
			   ev->dev == 0 ? "gpio_keys" :
			   (ev->dev == 1 ? "omc_keys" : "unknown"),
			   ev->type, ev->code, ev->value,
			   (unsigned long long)ev->ts_ns);
	}
	return 0;
}

static int n3_input_open(struct inode *inode, struct file *file)
{
	(void)inode;
	return single_open(file, n3_input_show, NULL);
}

static const struct file_operations n3_input_fops = {
	.owner = THIS_MODULE,
	.open = n3_input_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = single_release,
};

static int __init n3_input_init(void)
{
	int ret;

	ret = input_register_handler(&n3_input_handler);
	if (ret) {
		printk(KERN_INFO
		       "n3_input_probe: input_register_handler failed ret=%d\n",
		       ret);
		return ret;
	}
	n3_input_proc = proc_create("n3_input_probe", 0444, NULL,
				    &n3_input_fops);
	if (!n3_input_proc) {
		input_unregister_handler(&n3_input_handler);
		return -ENOMEM;
	}
	printk(KERN_INFO
	       "n3_input_probe: loaded proc=/proc/n3_input_probe observer=gpio_keys,omc_keys read_only=1\n");
	return 0;
}

static void __exit n3_input_exit(void)
{
	proc_remove(n3_input_proc);
	input_unregister_handler(&n3_input_handler);
	printk(KERN_INFO "n3_input_probe: unloaded\n");
}

module_init(n3_input_init);
module_exit(n3_input_exit);

MODULE_LICENSE("GPL v2");
MODULE_DESCRIPTION("OpenDJI N3 read-only input_handler key observer");
