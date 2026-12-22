/*
 * Host tests for the pure n3_selinux_dmslice helpers.
 * Build: cc -O2 -Wall -Wextra -Werror -std=c11 test_n3_selinux_dmslice.c -o /tmp/t
 */
#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <linux/dm-ioctl.h>

#include "../n3_selinux_dmslice_lib.h"

static int failures;
static int checks;

#define CHECK(cond) do { \
	checks++; \
	if (!(cond)) { \
		fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		failures++; \
	} \
} while (0)

#define CHECK_EQ_INT(a, b) do { \
	long long _a = (long long)(a), _b = (long long)(b); \
	checks++; \
	if (_a != _b) { \
		fprintf(stderr, "FAIL %s:%d: %s == %lld, expected %lld\n", \
			__FILE__, __LINE__, #a, _a, _b); \
		failures++; \
	} \
} while (0)

#define CHECK_EQ_U64(a, b) do { \
	uint64_t _a = (uint64_t)(a), _b = (uint64_t)(b); \
	checks++; \
	if (_a != _b) { \
		fprintf(stderr, "FAIL %s:%d: %s == %llu, expected %llu\n", \
			__FILE__, __LINE__, #a, (unsigned long long)_a, \
			(unsigned long long)_b); \
		failures++; \
	} \
} while (0)

static char *write_temp_file(const char *data, size_t len)
{
	const char *tmpdir = getenv("TMPDIR");
	if (!tmpdir || !*tmpdir)
		tmpdir = "/tmp";
	char tmpl[1024];
	int n = snprintf(tmpl, sizeof(tmpl), "%s/n3_dmslice_test_XXXXXX", tmpdir);
	if (n < 0 || (size_t)n >= sizeof(tmpl))
		return NULL;
	int fd = mkstemp(tmpl);
	if (fd < 0)
		return NULL;
	size_t off = 0;
	while (off < len) {
		ssize_t w = write(fd, data + off, len - off);
		if (w <= 0) {
			close(fd);
			unlink(tmpl);
			return NULL;
		}
		off += (size_t)w;
	}
	if (close(fd) != 0) {
		unlink(tmpl);
		return NULL;
	}
	char *path = malloc(strlen(tmpl) + 1);
	if (!path) {
		unlink(tmpl);
		return NULL;
	}
	strcpy(path, tmpl);
	return path;
}

static int scan_str(const char *s, unsigned int maj, unsigned int min)
{
	FILE *f = tmpfile();
	if (!f)
		return -2;
	size_t len = strlen(s);
	if (len > 0 && fwrite(s, 1, len, f) != len) {
		fclose(f);
		return -2;
	}
	rewind(f);
	int rc = n3_dmslice_scan_mountinfo(f, maj, min);
	fclose(f);
	return rc;
}

static void test_parse_u64(void)
{
	static const struct { const char *s; uint64_t v; } good[] = {
		{ "0", 0 },
		{ "1", 1 },
		{ "253952", 253952 },
		{ "8192", 8192 },
		{ "010", 10 }, /* decimal, not octal */
		{ "0x10", 16 },
		{ "0Xff", 255 },
		{ "0xFFFFFFFFFFFFFFFF", UINT64_MAX },
		{ "18446744073709551615", UINT64_MAX },
	};
	for (size_t i = 0; i < sizeof(good) / sizeof(good[0]); i++) {
		uint64_t v = 12345;
		enum n3_sectors_status st = n3_dmslice_parse_u64(good[i].s, &v);
		CHECK_EQ_INT(st, N3_SECTORS_OK);
		CHECK_EQ_U64(v, good[i].v);
	}

	static const char *bad[] = {
		"", "+", "+1", "-0", "-1", " 1", "1 ", "1\t", "1\n",
		"1x", "0x", "0X", "0x1g", "0xz", "0x-1", "1,2", ".",
		"18446744073709551616",
		"999999999999999999999999999999",
		"0x10000000000000000",
		"0xFFFFFFFFFFFFFFFFF",
	};
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
		uint64_t v = 12345;
		enum n3_sectors_status st = n3_dmslice_parse_u64(bad[i], &v);
		CHECK(st != N3_SECTORS_OK);
		CHECK_EQ_U64(v, 12345);
	}

	uint64_t v = 1;
	CHECK(n3_dmslice_parse_u64(NULL, &v) != N3_SECTORS_OK);
	CHECK(n3_dmslice_parse_u64("1", NULL) != N3_SECTORS_OK);
}

static void test_range(void)
{
	CHECK_EQ_INT(n3_dmslice_check_range(0, 0, 4096), N3_RANGE_ZERO_LEN);
	CHECK_EQ_INT(n3_dmslice_check_range(4, 0, 4096), N3_RANGE_ZERO_LEN);
	CHECK_EQ_INT(n3_dmslice_check_range(0, 1, 0), N3_RANGE_TOO_LARGE);
	CHECK_EQ_INT(n3_dmslice_check_range(0, 8, 4096), N3_RANGE_OK);
	CHECK_EQ_INT(n3_dmslice_check_range(0, 9, 4096), N3_RANGE_TOO_LARGE);
	CHECK_EQ_INT(n3_dmslice_check_range(4, 4, 4096), N3_RANGE_OK);
	CHECK_EQ_INT(n3_dmslice_check_range(5, 4, 4096), N3_RANGE_TOO_LARGE);
	CHECK_EQ_INT(n3_dmslice_check_range(8, 1, 4096), N3_RANGE_TOO_LARGE);

	CHECK_EQ_INT(n3_dmslice_check_range(UINT64_MAX, 1, UINT64_MAX), N3_RANGE_OVERFLOW);
	CHECK_EQ_INT(n3_dmslice_check_range(UINT64_MAX - 1, 2, UINT64_MAX), N3_RANGE_OVERFLOW);
	CHECK_EQ_INT(n3_dmslice_check_range(UINT64_MAX - 4, 8, UINT64_MAX), N3_RANGE_OVERFLOW);

	uint64_t large = (uint64_t)1 << 63;
	uint64_t large_sectors = large / N3_DMSLICE_SECTOR_SIZE;
	CHECK_EQ_INT(n3_dmslice_check_range(large_sectors - 8, 8, large), N3_RANGE_OK);
	CHECK_EQ_INT(n3_dmslice_check_range(large_sectors - 8, 9, large), N3_RANGE_TOO_LARGE);
	CHECK_EQ_INT(n3_dmslice_check_range(large_sectors, 1, large), N3_RANGE_TOO_LARGE);
}

static void test_name(void)
{
	CHECK(n3_dmslice_valid_name("n3_selinux_slice", DM_NAME_LEN));
	CHECK(n3_dmslice_valid_name("a", DM_NAME_LEN));
	CHECK(n3_dmslice_valid_name("a.b-c_d", DM_NAME_LEN));
	CHECK(!n3_dmslice_valid_name("", DM_NAME_LEN));
	CHECK(!n3_dmslice_valid_name(NULL, DM_NAME_LEN));
	CHECK(!n3_dmslice_valid_name("a/b", DM_NAME_LEN));
	CHECK(!n3_dmslice_valid_name("a b", DM_NAME_LEN));
	CHECK(!n3_dmslice_valid_name("a\tb", DM_NAME_LEN));
	CHECK(!n3_dmslice_valid_name("a\nb", DM_NAME_LEN));
	CHECK(!n3_dmslice_valid_name("a\x7f" "b", DM_NAME_LEN));
	CHECK(!n3_dmslice_valid_name(" ", DM_NAME_LEN));
	CHECK(!n3_dmslice_valid_name("abc", 0));
	CHECK(!n3_dmslice_valid_name("abc", 3)); /* no NUL within 3 bytes */
	CHECK(n3_dmslice_valid_name("ab", 3));

	char max_name[DM_NAME_LEN];
	memset(max_name, 'a', sizeof(max_name));
	max_name[DM_NAME_LEN - 1] = '\0';
	CHECK(n3_dmslice_valid_name(max_name, DM_NAME_LEN));
	max_name[DM_NAME_LEN - 1] = 'a';
	CHECK(!n3_dmslice_valid_name(max_name, DM_NAME_LEN));
}

static void test_mountinfo_parse(void)
{
	static const char *valid_lines[] = {
		"36 35 179:16 / /vendor ro,relatime shared:1 - ext4 /dev/block/mmcblk0p16 ro,errors=remount-ro",
		"37 35 179:16 /sub /mnt/bind rw,nosuid shared:2 master:1 - ext4 /dev/block/by-name/vendor rw",
		"36 35 179:16 / /vendor ro - ext4 /dev/block/mmcblk0p16 ro",
		"1 0 0:50 / / rw shared:1 - tmpfs tmpfs rw",
	};
	for (size_t i = 0; i < sizeof(valid_lines) / sizeof(valid_lines[0]); i++) {
		unsigned int maj = 0, min = 0;
		enum n3_mountinfo_status st = n3_dmslice_parse_mountinfo_line(
			valid_lines[i], strlen(valid_lines[i]), &maj, &min);
		CHECK_EQ_INT(st, N3_MOUNTINFO_OK);
		if (i == 3) {
			CHECK_EQ_INT(maj, 0);
			CHECK_EQ_INT(min, 50);
		} else {
			CHECK_EQ_INT(maj, 179);
			CHECK_EQ_INT(min, 16);
		}
	}

	static const char *bad_lines[] = {
		"",
		"36 35 179:16 / /vendor ro - ext4",
		"36 35 179:16 / /vendor ro - ext4 /dev/block/x",
		"36 35 179:16 / /vendor ro ext4 /dev/x ro",
		"36 35 179:16 / /vendor ro - ext4 /dev/x ro extra",
		"36 35 179 / /vendor ro - ext4 /dev/x ro",
		"36 35 :16 / /vendor ro - ext4 /dev/x ro",
		"36 35 179: / /vendor ro - ext4 /dev/x ro",
		"36 35 179:16:1 / /vendor ro - ext4 /dev/x ro",
		"36 35 -1:16 / /vendor ro - ext4 /dev/x ro",
		"36 35 +1:16 / /vendor ro - ext4 /dev/x ro",
		"36 35 179:x / /vendor ro - ext4 /dev/x ro",
		"36 35 4294967296:0 / /vendor ro - ext4 /dev/x ro",
		"x 35 179:16 / /vendor ro - ext4 /dev/x ro",
		"36 x 179:16 / /vendor ro - ext4 /dev/x ro",
		"36 35 179:16 vendor /vendor ro - ext4 /dev/x ro",
		"36 35 179:16 / vendor ro - ext4 /dev/x ro",
		"36 35 179:16 / /vendor - - ext4 /dev/x ro",
		"36 35 179:16 / /vendor ro - ext4 /dev/x ro\n",
		"36 35 179:16 / /vendor ro  - ext4 /dev/x ro",
		" 36 35 179:16 / /vendor ro - ext4 /dev/x ro",
		"36 35 179:16 / /vendor ro - ext4 /dev/x ro ",
		"36 35 179:16\t/ /vendor ro - ext4 /dev/x ro",
	};
	for (size_t i = 0; i < sizeof(bad_lines) / sizeof(bad_lines[0]); i++) {
		unsigned int maj = 0, min = 0;
		enum n3_mountinfo_status st = n3_dmslice_parse_mountinfo_line(
			bad_lines[i], strlen(bad_lines[i]), &maj, &min);
		CHECK_EQ_INT(st, N3_MOUNTINFO_MALFORMED);
	}

	CHECK_EQ_INT(n3_dmslice_parse_mountinfo_line(NULL, 0, NULL, NULL),
		     N3_MOUNTINFO_MALFORMED);
}

static void test_mountinfo_scan(void)
{
	const char *table =
		"1 0 8:1 / / rw - ext4 /dev/sda1 rw\n"
		"36 35 179:16 / /vendor ro,relatime shared:1 - ext4 /dev/block/by-name/vendor ro\n"
		"37 35 179:16 /sub /mnt/bind rw shared:2 - ext4 /dev/block/mmcblk0p16 rw\n";
	CHECK_EQ_INT(scan_str(table, 179, 16), 1);
	CHECK_EQ_INT(scan_str(table, 179, 17), 0);
	CHECK_EQ_INT(scan_str(table, 180, 16), 0);
	CHECK_EQ_INT(scan_str(table, 8, 1), 1);

	/* Empty readable table: no match, not an error. */
	CHECK_EQ_INT(scan_str("", 179, 16), 0);

	/* Malformed/truncated mountinfo fails closed with -1. */
	CHECK_EQ_INT(scan_str("garbage\n", 179, 16), -1);
	CHECK_EQ_INT(scan_str("36 35 179 / /vendor ro - ext4 /dev/x ro\n", 179, 16), -1);
	CHECK_EQ_INT(scan_str("\n", 179, 16), -1);
	CHECK_EQ_INT(scan_str("36 35 179:16 / /vendor ro - ext4 /dev/x ro", 179, 16), -1);
	CHECK_EQ_INT(scan_str("36 35 179:16 / /vendor ro - ext4 /dev/x ro\r\n", 179, 16), -1);
	CHECK_EQ_INT(scan_str("1 0 8:1 / / rw - ext4 /dev/sda1 rw\ngarbage\n", 179, 16), -1);
	CHECK_EQ_INT(scan_str("36 35 179:16 / /vendor ro - ext4 /dev/x ro\ngarbage\n", 179, 16), -1);
	CHECK_EQ_INT(scan_str("36 35 179:16 / /vendor ro - ext4 /dev/x ro\n"
			      "garbage", 179, 16), -1);
}

static void test_mounted_path(void)
{
	const char *table =
		"36 35 179:16 / /vendor ro,relatime shared:1 - ext4 /dev/block/by-name/vendor ro\n";
	char *path = write_temp_file(table, strlen(table));
	CHECK(path != NULL);
	if (path) {
		CHECK_EQ_INT(n3_dmslice_mounted_path(path, 179, 16), 1);
		CHECK_EQ_INT(n3_dmslice_mounted_path(path, 179, 17), 0);
		CHECK_EQ_INT(n3_dmslice_mounted_path(path, 180, 16), 0);
		unlink(path);
		free(path);
	}

	/* Unreadable mount table must fail closed. */
	CHECK_EQ_INT(n3_dmslice_mounted_path("/nonexistent/n3_dmslice_mountinfo", 179, 16), -1);
	CHECK_EQ_INT(n3_dmslice_mounted_path(NULL, 179, 16), -1);
	/* A directory cannot be read as a mount table. */
	CHECK_EQ_INT(n3_dmslice_mounted_path("/", 179, 16), -1);

	const char *truncated = "36 35 179:16 / /vendor ro - ext4 /dev/x ro";
	path = write_temp_file(truncated, strlen(truncated));
	CHECK(path != NULL);
	if (path) {
		CHECK_EQ_INT(n3_dmslice_mounted_path(path, 179, 16), -1);
		unlink(path);
		free(path);
	}
}

static void test_target_build_and_layout(void)
{
	char dst[64];
	uint32_t next = 0;
	CHECK_EQ_INT(n3_dmslice_build_target_params(dst, sizeof(dst), 8, 1, 12345,
						    sizeof(struct dm_target_spec), &next), 0);
	CHECK(strcmp(dst, "8:1 12345") == 0);
	size_t raw = sizeof(struct dm_target_spec) + strlen("8:1 12345") + 1;
	size_t expected_next = (raw + 7u) & ~(size_t)7u;
	CHECK_EQ_U64(next, expected_next);
	CHECK((next % 8) == 0);

	next = 0;
	CHECK_EQ_INT(n3_dmslice_build_target_params(dst, sizeof(dst), 8, 1, UINT64_MAX,
						    sizeof(struct dm_target_spec), &next), 0);
	CHECK(strcmp(dst, "8:1 18446744073709551615") == 0);
	CHECK((next % 8) == 0);

	CHECK_EQ_INT(n3_dmslice_build_target_params(dst, 10, 8, 1, 12345,
						    40, &next), 0);
	CHECK_EQ_INT(n3_dmslice_build_target_params(dst, 9, 8, 1, 12345,
						    40, &next), -1);
	CHECK_EQ_INT(n3_dmslice_build_target_params(dst, 1, 8, 1, 12345,
						    40, &next), -1);
	CHECK_EQ_INT(n3_dmslice_build_target_params(dst, 0, 8, 1, 12345,
						    40, &next), -1);
	CHECK_EQ_INT(n3_dmslice_build_target_params(NULL, sizeof(dst), 8, 1, 12345,
						    40, &next), -1);
	CHECK_EQ_INT(n3_dmslice_build_target_params(dst, sizeof(dst), 8, 1, 12345,
						    40, NULL), -1);
	CHECK_EQ_INT(n3_dmslice_build_target_params(dst, sizeof(dst), 8, 1, 12345,
						    SIZE_MAX - 4, &next), -1);
	CHECK_EQ_INT(n3_dmslice_build_target_params(dst, sizeof(dst), 8, 1, 12345,
						    (size_t)UINT32_MAX - 4, &next), -1);

	/* Layout checks using real dm_ioctl/dm_target_spec sizes. */
	const uint32_t io_size = (uint32_t)sizeof(struct dm_ioctl);
	const uint32_t target_size = (uint32_t)sizeof(struct dm_target_spec);
	CHECK(_Alignof(struct dm_ioctl) >= _Alignof(struct dm_target_spec));
	CHECK(sizeof(struct dm_ioctl) % _Alignof(struct dm_target_spec) == 0);
	CHECK(n3_dmslice_layout_valid(16384, io_size, target_size,
				      io_size, 16384, (uint32_t)expected_next));
	CHECK(!n3_dmslice_layout_valid(16384, io_size, target_size,
				       io_size, 20000, (uint32_t)expected_next));
	CHECK(!n3_dmslice_layout_valid(16384, io_size, target_size,
				       io_size - 1, 16384, (uint32_t)expected_next));
	CHECK(!n3_dmslice_layout_valid(16384, io_size, target_size,
				       io_size, 200, (uint32_t)expected_next));
	CHECK(!n3_dmslice_layout_valid(16384, io_size, target_size,
				       io_size, 16384, target_size - 1));
	CHECK(!n3_dmslice_layout_valid(1024, 312, 40, 312, 400, 89));
	CHECK(n3_dmslice_layout_valid(1024, 312, 40, 312, 400, 88));
	CHECK(!n3_dmslice_layout_valid(1024, 312, 40, 312, 300, 56));
}

int main(void)
{
	test_parse_u64();
	test_range();
	test_name();
	test_mountinfo_parse();
	test_mountinfo_scan();
	test_mounted_path();
	test_target_build_and_layout();

	if (failures) {
		fprintf(stderr, "%d of %d checks failed\n", failures, checks);
		return 1;
	}
	printf("ok: %d checks\n", checks);
	return 0;
}
