/*
 * Pure host-testable helpers for n3_selinux_dmslice.
 *
 * These helpers do not depend on device-mapper or kernel headers so the same
 * logic can be compiled and tested on the host. The device binary includes
 * this header and calls these functions directly.
 */
#ifndef N3_SELINUX_DMSLICE_LIB_H
#define N3_SELINUX_DMSLICE_LIB_H

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* dm-linear uses 512-byte sectors. */
#define N3_DMSLICE_SECTOR_SIZE 512u
/* Defensive upper bound for one /proc/self/mountinfo line. */
#define N3_DMSLICE_MOUNTINFO_LINE_MAX (1u << 20)

/* Parse a non-negative sector count: decimal digits, or 0x/0X hex digits. */
enum n3_sectors_status {
	N3_SECTORS_OK = 0,
	N3_SECTORS_EMPTY,
	N3_SECTORS_BAD_CHAR,
	N3_SECTORS_OVERFLOW,
};

static inline enum n3_sectors_status
n3_dmslice_parse_u64(const char *s, uint64_t *out)
{
	if (!s || !out || !*s)
		return N3_SECTORS_EMPTY;

	unsigned base = 10;
	const char *p = s;
	if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
		base = 16;
		p += 2;
		if (!*p)
			return N3_SECTORS_BAD_CHAR;
	}

	uint64_t v = 0;
	for (; *p; p++) {
		unsigned digit;
		if (*p >= '0' && *p <= '9')
			digit = (unsigned)(*p - '0');
		else if (base == 16 && *p >= 'a' && *p <= 'f')
			digit = (unsigned)(*p - 'a' + 10);
		else if (base == 16 && *p >= 'A' && *p <= 'F')
			digit = (unsigned)(*p - 'A' + 10);
		else
			return N3_SECTORS_BAD_CHAR;
		if (digit >= base)
			return N3_SECTORS_BAD_CHAR;
		if (v > (UINT64_MAX - digit) / base)
			return N3_SECTORS_OVERFLOW;
		v = v * base + digit;
	}
	*out = v;
	return N3_SECTORS_OK;
}

/* Validate a sector range against a device size in bytes. */
enum n3_range_status {
	N3_RANGE_OK = 0,
	N3_RANGE_ZERO_LEN,
	N3_RANGE_OVERFLOW,
	N3_RANGE_TOO_LARGE,
};

static inline enum n3_range_status
n3_dmslice_check_range(uint64_t start, uint64_t len, uint64_t device_bytes)
{
	if (len == 0)
		return N3_RANGE_ZERO_LEN;
	if (start > UINT64_MAX - len)
		return N3_RANGE_OVERFLOW;
	uint64_t end = start + len;
	uint64_t device_sectors = device_bytes / N3_DMSLICE_SECTOR_SIZE;
	if (end > device_sectors)
		return N3_RANGE_TOO_LARGE;
	return N3_RANGE_OK;
}

/* Validate a device-mapper name against a NUL-terminated buffer of max_len. */
static inline int
n3_dmslice_valid_name(const char *name, size_t max_len)
{
	if (!name || max_len == 0)
		return 0;
	for (size_t i = 0; i < max_len; i++) {
		unsigned char c = (unsigned char)name[i];
		if (c == '\0')
			return i > 0;
		if (c <= 0x20 || c == 0x7f || c == '/')
			return 0;
	}
	/* No NUL terminator within the buffer: too long. */
	return 0;
}

/* Parse the numeric major:minor field of a mountinfo line. */
static inline int
n3_dmslice_parse_uint_field(const char *p, size_t n, unsigned int *out)
{
	if (!p || n == 0)
		return 0;
	unsigned int v = 0;
	for (size_t i = 0; i < n; i++) {
		if (p[i] < '0' || p[i] > '9')
			return 0;
		unsigned digit = (unsigned)(p[i] - '0');
		if (v > (UINT_MAX - digit) / 10u)
			return 0;
		v = v * 10u + digit;
	}
	if (out)
		*out = v;
	return 1;
}

static inline int
n3_dmslice_parse_dev_field(const char *p, size_t n,
		unsigned int *major_out, unsigned int *minor_out)
{
	const char *colon = memchr(p, ':', n);
	if (!colon)
		return 0;
	size_t left = (size_t)(colon - p);
	size_t right = n - left - 1;
	if (memchr(colon + 1, ':', right))
		return 0;
	unsigned int maj, min;
	if (!n3_dmslice_parse_uint_field(p, left, &maj))
		return 0;
	if (!n3_dmslice_parse_uint_field(colon + 1, right, &min))
		return 0;
	*major_out = maj;
	*minor_out = min;
	return 1;
}

enum n3_mountinfo_status {
	N3_MOUNTINFO_OK = 0,
	N3_MOUNTINFO_MALFORMED = -1,
};

struct n3_mount_token {
	const char *p;
	size_t n;
};

/*
 * Parse one /proc/self/mountinfo line without its trailing newline.
 * Strict format check:
 *   id parent major:minor root mountpoint options [optional...] - fstype source superopts
 * Rejects malformed or truncated lines (including embedded control bytes).
 */
static inline enum n3_mountinfo_status
n3_dmslice_parse_mountinfo_line(const char *line, size_t len,
		unsigned int *major_out, unsigned int *minor_out)
{
	if (!line || len == 0)
		return N3_MOUNTINFO_MALFORMED;

	for (size_t i = 0; i < len; i++) {
		unsigned char c = (unsigned char)line[i];
		if (c < 0x20 || c == 0x7f)
			return N3_MOUNTINFO_MALFORMED;
	}

	struct n3_mount_token tok[64];
	size_t nt = 0;
	size_t i = 0;
	while (i < len) {
		size_t start = i;
		while (i < len && line[i] != ' ')
			i++;
		if (i == start)
			return N3_MOUNTINFO_MALFORMED;
		if (nt >= sizeof(tok) / sizeof(tok[0]))
			return N3_MOUNTINFO_MALFORMED;
		tok[nt].p = line + start;
		tok[nt].n = i - start;
		nt++;
		if (i < len) {
			i++; /* skip the single separator space */
			if (i >= len || line[i] == ' ')
				return N3_MOUNTINFO_MALFORMED;
		}
	}

	/* Six mandatory fields, separator, fstype, source, super options. */
	if (nt < 10)
		return N3_MOUNTINFO_MALFORMED;

	if (!n3_dmslice_parse_uint_field(tok[0].p, tok[0].n, NULL))
		return N3_MOUNTINFO_MALFORMED;
	if (!n3_dmslice_parse_uint_field(tok[1].p, tok[1].n, NULL))
		return N3_MOUNTINFO_MALFORMED;

	unsigned int maj, min;
	if (!n3_dmslice_parse_dev_field(tok[2].p, tok[2].n, &maj, &min))
		return N3_MOUNTINFO_MALFORMED;

	if (tok[3].p[0] != '/' || tok[4].p[0] != '/')
		return N3_MOUNTINFO_MALFORMED;

	/* Field 6 (index 5) is mount options and cannot be the "-" separator. */
	if (tok[5].n == 1 && tok[5].p[0] == '-')
		return N3_MOUNTINFO_MALFORMED;

	size_t sep = 6;
	while (sep < nt && !(tok[sep].n == 1 && tok[sep].p[0] == '-'))
		sep++;
	if (sep == nt)
		return N3_MOUNTINFO_MALFORMED;
	/* Exactly fstype, source and super options must follow "-". */
	if (nt - sep != 4)
		return N3_MOUNTINFO_MALFORMED;

	if (major_out)
		*major_out = maj;
	if (minor_out)
		*minor_out = min;
	return N3_MOUNTINFO_OK;
}

/*
 * Scan a mountinfo stream for a mount whose major:minor matches.
 * Returns 1 if mounted, 0 if not mounted, -1 on any read/parse error
 * (fail closed: the caller must refuse the map).
 */
static inline int
n3_dmslice_scan_mountinfo(FILE *f, unsigned int dev_major, unsigned int dev_minor)
{
	if (!f)
		return -1;

	char *line = NULL;
	size_t cap = 0;
	size_t len = 0;
	int found = 0;
	int rc = 0;

	for (;;) {
		int c = fgetc(f);
		if (c == EOF) {
			if (ferror(f)) {
				rc = -1;
				break;
			}
			/* A line without a trailing newline is truncated. */
			if (len != 0) {
				rc = -1;
				break;
			}
			rc = found ? 1 : 0;
			break;
		}
		if (c == '\n') {
			if (len == 0) {
				rc = -1;
				break;
			}
			unsigned int maj, min;
			if (n3_dmslice_parse_mountinfo_line(line, len, &maj, &min) != N3_MOUNTINFO_OK) {
				rc = -1;
				break;
			}
			if (maj == dev_major && min == dev_minor)
				found = 1;
			len = 0;
			continue;
		}
		if (len >= N3_DMSLICE_MOUNTINFO_LINE_MAX) {
			rc = -1;
			break;
		}
		if (len == cap) {
			size_t ncap = cap ? cap * 2 : 512;
			if (ncap > N3_DMSLICE_MOUNTINFO_LINE_MAX)
				ncap = N3_DMSLICE_MOUNTINFO_LINE_MAX;
			char *nline = realloc(line, ncap);
			if (!nline) {
				rc = -1;
				break;
			}
			line = nline;
			cap = ncap;
		}
		line[len++] = (char)c;
	}

	free(line);
	return rc;
}

/*
 * Open path and scan it for a mount matching dev_major:dev_minor.
 * Returns 1 mounted, 0 not mounted, -1 error (unreadable table etc).
 */
static inline int
n3_dmslice_mounted_path(const char *path, unsigned int dev_major, unsigned int dev_minor)
{
	if (!path)
		return -1;
	FILE *f = fopen(path, "r");
	if (!f)
		return -1;
	int rc = n3_dmslice_scan_mountinfo(f, dev_major, dev_minor);
	int close_rc = fclose(f);
	if (rc == 0 && close_rc != 0)
		rc = -1;
	return rc;
}

/*
 * Format dm-linear target params into dst and compute the 8-byte-aligned
 * dm_target_spec.next offset (from the start of the target spec).
 * Returns 0 on success, -1 if the output would be truncated/overflow.
 */
static inline int
n3_dmslice_build_target_params(char *dst, size_t cap,
		unsigned int dev_major, unsigned int dev_minor,
		uint64_t sector_start, size_t target_spec_size,
		uint32_t *next_out)
{
	if (!dst || cap == 0 || !next_out)
		return -1;
	int n = snprintf(dst, cap, "%u:%u %llu", dev_major, dev_minor,
			(unsigned long long)sector_start);
	if (n < 0 || (size_t)n >= cap)
		return -1;
	size_t param_size = (size_t)n + 1;
	if (target_spec_size > SIZE_MAX - param_size)
		return -1;
	size_t raw = target_spec_size + param_size;
	if (raw > SIZE_MAX - 7u)
		return -1;
	size_t aligned = (raw + 7u) & ~(size_t)7u;
	if (aligned > UINT32_MAX)
		return -1;
	*next_out = (uint32_t)aligned;
	return 0;
}

/*
 * Check dm_ioctl data_start/data_size and target payload bounds.
 * Returns 1 if consistent, 0 otherwise.
 */
static inline int
n3_dmslice_layout_valid(size_t buf_size, size_t io_size, size_t target_size,
		uint32_t data_start, uint32_t data_size, uint32_t next)
{
	if ((size_t)data_size > buf_size)
		return 0;
	if (io_size > (size_t)data_size || (size_t)data_start < io_size)
		return 0;
	if ((size_t)data_start > (size_t)data_size)
		return 0;
	if ((size_t)next < target_size)
		return 0;
	if ((size_t)next > (size_t)data_size - (size_t)data_start)
		return 0;
	return 1;
}

#endif /* N3_SELINUX_DMSLICE_LIB_H */
