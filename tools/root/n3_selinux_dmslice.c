/*
 * n3_selinux_dmslice: expose a slice of an unmounted block device as its own
 * dm-linear device. The N3 kernel has no loop driver, so this is how an image
 * stored inside a partition gets a block device that can be mounted.
 *
 * Usage:
 *   n3_selinux_dmslice map <name> ro|rw <blkdev> <start_sectors> <len_sectors>
 *   n3_selinux_dmslice remove <name>
 * Sectors are 512 bytes. On success map prints "dev <major>:<minor> <mode>".
 *
 * The new device covers only the requested slice, so writes to it cannot reach
 * the rest of the partition. A mounted <blkdev> is refused; if the mount table
 * cannot be read or parsed, the map is refused as well.
 *
 * Build: aarch64-linux-android28-clang -O2 -static -s -o n3_selinux_dmslice n3_selinux_dmslice.c
 */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <linux/dm-ioctl.h>
#include <linux/fs.h>

#include "n3_selinux_dmslice_lib.h"

#define BUFSZ 16384
#define MOUNTINFO_PATH "/proc/self/mountinfo"

static _Alignas(struct dm_ioctl) unsigned char buf[BUFSZ];

_Static_assert(_Alignof(struct dm_ioctl) >= _Alignof(struct dm_target_spec),
	       "buffer alignment must satisfy dm_ioctl and dm_target_spec");
_Static_assert(sizeof(struct dm_ioctl) % _Alignof(struct dm_target_spec) == 0,
	       "dm_target_spec after dm_ioctl would be misaligned");
_Static_assert(BUFSZ >= sizeof(struct dm_ioctl) + sizeof(struct dm_target_spec),
	       "buffer too small for dm header and target");
_Static_assert(sizeof("linear") <= DM_MAX_TYPE_NAME,
	       "linear target type does not fit dm_target_spec");

static struct dm_ioctl *hdr(const char *name, unsigned flags) {
	memset(buf, 0, BUFSZ);
	struct dm_ioctl *io = (struct dm_ioctl *)buf;
	if (!n3_dmslice_valid_name(name, sizeof(io->name)))
		return NULL;
	io->version[0] = DM_VERSION_MAJOR;
	io->data_size = BUFSZ;
	io->data_start = sizeof(*io);
	io->flags = flags;
	memcpy(io->name, name, strlen(name) + 1);
	return io;
}

static int dm(int fd, unsigned long cmd, struct dm_ioctl *io, const char *what) {
	if (ioctl(fd, cmd, io) < 0) {
		perror(what);
		return -1;
	}
	return 0;
}

/* Query the block device size in bytes; fail closed if it cannot be read. */
static int block_device_bytes(const char *dev, uint64_t *out) {
	int fd = open(dev, O_RDONLY);
	if (fd < 0) {
		perror("open blkdev");
		return -1;
	}
	uint64_t bytes = 0;
	if (ioctl(fd, BLKGETSIZE64, &bytes) < 0) {
		perror("BLKGETSIZE64");
		close(fd);
		return -1;
	}
	if (close(fd) < 0) {
		perror("close blkdev");
		return -1;
	}
	*out = bytes;
	return 0;
}

static int map(int ctl_fd, int argc, char **argv) {
	if (argc != 7) {
		fprintf(stderr, "map <name> ro|rw <blkdev> <start_sectors> <len_sectors>\n");
		return 2;
	}
	const char *name = argv[2], *mode = argv[3], *blkdev = argv[4];
	unsigned flags;
	if (!strcmp(mode, "rw"))
		flags = 0;
	else if (!strcmp(mode, "ro"))
		flags = DM_READONLY_FLAG;
	else {
		fprintf(stderr, "mode must be ro or rw\n");
		return 2;
	}
	if (!n3_dmslice_valid_name(name, DM_NAME_LEN)) {
		fprintf(stderr, "invalid dm name\n");
		return 2;
	}

	uint64_t start, len;
	if (n3_dmslice_parse_u64(argv[5], &start) != N3_SECTORS_OK) {
		fprintf(stderr, "invalid start_sectors\n");
		return 2;
	}
	if (n3_dmslice_parse_u64(argv[6], &len) != N3_SECTORS_OK) {
		fprintf(stderr, "invalid len_sectors\n");
		return 2;
	}
	if (len == 0) {
		fprintf(stderr, "len_sectors must be > 0\n");
		return 2;
	}

	struct stat st;
	if (stat(blkdev, &st) < 0) {
		perror("stat");
		return 1;
	}
	if (!S_ISBLK(st.st_mode)) {
		fprintf(stderr, "%s is not a block device\n", blkdev);
		return 1;
	}

	unsigned int dev_major = major(st.st_rdev);
	unsigned int dev_minor = minor(st.st_rdev);
	int mounted = n3_dmslice_mounted_path(MOUNTINFO_PATH, dev_major, dev_minor);
	if (mounted < 0) {
		fprintf(stderr, "cannot read %s, refusing\n", MOUNTINFO_PATH);
		return 1;
	}
	if (mounted > 0) {
		fprintf(stderr, "%s is mounted, refusing\n", blkdev);
		return 1;
	}

	uint64_t device_bytes;
	if (block_device_bytes(blkdev, &device_bytes))
		return 1;
	enum n3_range_status range = n3_dmslice_check_range(start, len, device_bytes);
	if (range != N3_RANGE_OK) {
		if (range == N3_RANGE_ZERO_LEN)
			fprintf(stderr, "len_sectors must be > 0\n");
		else if (range == N3_RANGE_OVERFLOW)
			fprintf(stderr, "start_sectors + len_sectors overflows\n");
		else
			fprintf(stderr, "slice %llu+%llu exceeds %s size (%llu bytes)\n",
				(unsigned long long)start, (unsigned long long)len,
				blkdev, (unsigned long long)device_bytes);
		return 2;
	}

	struct dm_ioctl *io = hdr(name, flags);
	if (!io) {
		fprintf(stderr, "invalid dm name\n");
		return 2;
	}
	if (dm(ctl_fd, DM_DEV_CREATE, io, "DM_DEV_CREATE"))
		return 1;

	/* One linear target: sectors 0..len of the new device map to start.. of blkdev. */
	io = hdr(name, flags);
	if (!io) {
		fprintf(stderr, "invalid dm name\n");
		goto fail;
	}
	struct dm_target_spec *t = (struct dm_target_spec *)(buf + sizeof(*io));
	t->length = len;
	memcpy(t->target_type, "linear", sizeof("linear"));
	char *param = (char *)(t + 1);
	size_t param_cap = BUFSZ - sizeof(*io) - sizeof(*t);
	uint32_t next;
	if (n3_dmslice_build_target_params(param, param_cap, dev_major, dev_minor,
					   start, sizeof(*t), &next)) {
		fprintf(stderr, "target parameters do not fit\n");
		goto fail;
	}
	t->next = next;
	io->target_count = 1;
	if (!n3_dmslice_layout_valid(BUFSZ, sizeof(*io), sizeof(*t),
				     io->data_start, io->data_size, t->next)) {
		fprintf(stderr, "invalid device-mapper buffer layout\n");
		goto fail;
	}
	if (dm(ctl_fd, DM_TABLE_LOAD, io, "DM_TABLE_LOAD"))
		goto fail;

	/* DM_DEV_SUSPEND without the suspend flag resumes, which activates the table. */
	io = hdr(name, 0);
	if (!io) {
		fprintf(stderr, "invalid dm name\n");
		goto fail;
	}
	if (dm(ctl_fd, DM_DEV_SUSPEND, io, "DM_DEV_SUSPEND"))
		goto fail;
	printf("dev %u:%u %s\n", major(io->dev), minor(io->dev), mode);
	return 0;
fail:
	{
		struct dm_ioctl *rm = hdr(name, 0);
		if (rm)
			dm(ctl_fd, DM_DEV_REMOVE, rm, "DM_DEV_REMOVE");
	}
	return 1;
}

int main(int argc, char **argv) {
	if (argc < 3) {
		fprintf(stderr, "usage: %s map <name> ro|rw <blkdev> <start_sectors> <len_sectors>\n"
		                "       %s remove <name>\n", argv[0], argv[0]);
		return 2;
	}
	int ctl_fd = open("/dev/device-mapper", O_RDWR);
	if (ctl_fd < 0) {
		perror("open /dev/device-mapper");
		return 1;
	}
	int rc;
	if (!strcmp(argv[1], "remove")) {
		struct dm_ioctl *io = hdr(argv[2], 0);
		if (!io) {
			fprintf(stderr, "invalid dm name\n");
			rc = 2;
		} else {
			rc = dm(ctl_fd, DM_DEV_REMOVE, io, "DM_DEV_REMOVE") ? 1 : 0;
		}
	} else if (!strcmp(argv[1], "map")) {
		rc = map(ctl_fd, argc, argv);
	} else {
		fprintf(stderr, "unknown command: %s\n", argv[1]);
		rc = 2;
	}
	close(ctl_fd);
	return rc;
}
