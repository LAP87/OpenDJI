// SPDX-License-Identifier: GPL-2.0
/*
 * n3_blk_trace: passive block-layer kprobe for PID/LBA attribution of eMMC
 * (mmcblk0) writes on N3 fw 01.00.0900 / build 29024.
 *
 * It hooks the exported blk_mq_start_request() entry, filters requests whose
 * rq_disk name is mmcblk0 (whole disk or partition), drops reads, and stores
 * bounded write events (pid/comm/op/part/sector/bytes/cmd_flags/jiffies) in a
 * 256-entry ring. /proc/n3_blk_trace prints a snapshot. Nothing in the request
 * path is modified: the pre_handler only reads request fields and returns 0.
 *
 * The module is intended for short controlled measurements (load, perform a
 * known eMMC write, read /proc/n3_blk_trace, rmmod). It does not open block
 * devices, change sysfs/sysctls, stop services or write persistent files.
 */

#include <linux/module.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/kprobes.h>
#include <linux/ptrace.h>
#include <linux/sched.h>
#include <linux/blkdev.h>
#include <linux/blk_types.h>
#include <linux/genhd.h>
#include <linux/seq_file.h>
#include <linux/proc_fs.h>
#include <linux/fs.h>
#include <linux/spinlock.h>
#include <linux/jiffies.h>
#include <linux/errno.h>

#define N3_BLK_RING_SIZE 256U
#define N3_BLK_COMM_LEN 16

struct n3_blk_event {
	u64 jiffies;
	u64 sector;
	u32 bytes;
	u32 op;
	u32 cmd_flags;
	u32 partno;
	s32 pid;
	char comm[N3_BLK_COMM_LEN];
};

static struct n3_blk_event n3_blk_ring[N3_BLK_RING_SIZE];
static struct n3_blk_event n3_blk_snapshot[N3_BLK_RING_SIZE];
static DEFINE_RAW_SPINLOCK(n3_blk_lock);
static unsigned int n3_blk_head;
static u64 n3_blk_total;
static struct proc_dir_entry *n3_blk_proc;

static bool n3_disk_is_emmc(const struct gendisk *disk)
{
	static const char prefix[] = "mmcblk0";
	int i;

	if (!disk)
		return false;
	for (i = 0; i < 7; i++) {
		if (disk->disk_name[i] != prefix[i])
			return false;
	}
	return disk->disk_name[7] == '\0' || disk->disk_name[7] == 'p';
}

static int n3_blk_pre(struct kprobe *p, struct pt_regs *regs)
{
	struct request *rq;
	struct n3_blk_event *ev;
	unsigned long flags;
	unsigned int op;
	int i;

	(void)p;
	rq = (struct request *)regs->regs[0];
	if (!rq || !rq->rq_disk || !n3_disk_is_emmc(rq->rq_disk))
		return 0;
	op = req_op(rq);
	if (op == REQ_OP_READ)
		return 0;

	raw_spin_lock_irqsave(&n3_blk_lock, flags);
	ev = &n3_blk_ring[n3_blk_head];
	ev->jiffies = (u64)jiffies;
	ev->sector = (u64)blk_rq_pos(rq);
	ev->bytes = blk_rq_bytes(rq);
	ev->op = op;
	ev->cmd_flags = rq->cmd_flags;
	ev->partno = rq->part ? rq->part->partno : 0;
	ev->pid = current->pid;
	for (i = 0; i < N3_BLK_COMM_LEN; i++)
		ev->comm[i] = '\0';
	for (i = 0; i < N3_BLK_COMM_LEN - 1 && current->comm[i]; i++)
		ev->comm[i] = current->comm[i];
	n3_blk_head = (n3_blk_head + 1U) & (N3_BLK_RING_SIZE - 1U);
	if (n3_blk_total != (u64)-1)
		n3_blk_total++;
	raw_spin_unlock_irqrestore(&n3_blk_lock, flags);
	return 0;
}

static int n3_blk_show(struct seq_file *m, void *v)
{
	unsigned long flags;
	unsigned int i;
	unsigned int head;
	unsigned int count;
	unsigned int start;
	u64 total;

	(void)v;
	raw_spin_lock_irqsave(&n3_blk_lock, flags);
	head = n3_blk_head;
	total = n3_blk_total;
	for (i = 0; i < N3_BLK_RING_SIZE; i++)
		n3_blk_snapshot[i] = n3_blk_ring[i];
	raw_spin_unlock_irqrestore(&n3_blk_lock, flags);

	count = total > N3_BLK_RING_SIZE ? N3_BLK_RING_SIZE : (unsigned int)total;
	start = total > N3_BLK_RING_SIZE ? head : 0;
	seq_printf(m, "n3_blk_trace target=mmcblk0 events=%u total=%llu\n",
		   count, (unsigned long long)total);
	for (i = 0; i < count; i++) {
		const struct n3_blk_event *ev =
			&n3_blk_snapshot[(start + i) & (N3_BLK_RING_SIZE - 1U)];

		seq_printf(m,
			   "pid=%d comm=%s op=%u part=%u sector=%llu bytes=%u cmd_flags=0x%08x jiffies=%llu\n",
			   ev->pid, ev->comm, ev->op, ev->partno,
			   (unsigned long long)ev->sector, ev->bytes,
			   ev->cmd_flags, (unsigned long long)ev->jiffies);
	}
	return 0;
}

static int n3_blk_open(struct inode *inode, struct file *file)
{
	(void)inode;
	return single_open(file, n3_blk_show, NULL);
}

static const struct file_operations n3_blk_fops = {
	.owner = THIS_MODULE,
	.open = n3_blk_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = single_release,
};

static struct kprobe n3_blk_kp = {
	.symbol_name = "blk_mq_start_request",
	.pre_handler = n3_blk_pre,
};

static int __init n3_blk_init(void)
{
	int ret;

	ret = register_kprobe(&n3_blk_kp);
	if (ret) {
		printk(KERN_INFO
		       "n3_blk_trace: register_kprobe failed ret=%d\n", ret);
		return ret;
	}
	n3_blk_proc = proc_create("n3_blk_trace", 0444, NULL, &n3_blk_fops);
	if (!n3_blk_proc) {
		unregister_kprobe(&n3_blk_kp);
		printk(KERN_INFO "n3_blk_trace: proc_create failed\n");
		return -ENOMEM;
	}
	printk(KERN_INFO
	       "n3_blk_trace: loaded kprobe=blk_mq_start_request filter=mmcblk0-writes proc=/proc/n3_blk_trace\n");
	return 0;
}

static void __exit n3_blk_exit(void)
{
	proc_remove(n3_blk_proc);
	unregister_kprobe(&n3_blk_kp);
	printk(KERN_INFO "n3_blk_trace: unloaded\n");
}

module_init(n3_blk_init);
module_exit(n3_blk_exit);

MODULE_LICENSE("GPL v2");
MODULE_DESCRIPTION("OpenDJI N3 passive mmcblk0 write kprobe");
