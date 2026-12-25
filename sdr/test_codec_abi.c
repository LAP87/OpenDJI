/* Host ABI checks for sdr/codec_abi.h (derived from N3 1300 module DWARF). */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "codec_abi.h"

#define CHECK(cond) do { if (!(cond)) { \
    printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failed++; } } while (0)

_Static_assert(sizeof(odji_enc_init_par_t) == 36, "enc_init_par size");
_Static_assert(offsetof(odji_enc_init_par_t, enc_width) == 0, "enc_width");
_Static_assert(offsetof(odji_enc_init_par_t, enc_height) == 4, "enc_height");
_Static_assert(offsetof(odji_enc_init_par_t, frame_rate) == 8, "frame_rate");
_Static_assert(offsetof(odji_enc_init_par_t, slice_cfg_cnt) == 12, "slice_cfg_cnt");
_Static_assert(offsetof(odji_enc_init_par_t, cfg_num_each_task) == 16, "cfg_num_each_task");
_Static_assert(offsetof(odji_enc_init_par_t, odd_even_mode) == 20, "odd_even_mode");
_Static_assert(offsetof(odji_enc_init_par_t, drv_work_mode) == 24, "drv_work_mode");
_Static_assert(offsetof(odji_enc_init_par_t, dvfs_enable) == 28, "dvfs_enable");
_Static_assert(offsetof(odji_enc_init_par_t, slice_rdy_check_enable) == 32, "slice_rdy_check_enable");

_Static_assert(sizeof(odji_h264_enc_cmd_node_t) == 264, "cmd_node size");
_Static_assert(offsetof(odji_h264_enc_cmd_node_t, inst_id) == 0, "inst_id");
_Static_assert(offsetof(odji_h264_enc_cmd_node_t, enc_num) == 8, "enc_num");
_Static_assert(offsetof(odji_h264_enc_cmd_node_t, send_otc_us) == 16, "send_otc_us");
_Static_assert(offsetof(odji_h264_enc_cmd_node_t, process_oct_us) == 24, "process_oct_us");
_Static_assert(offsetof(odji_h264_enc_cmd_node_t, hardlink_enable) == 32, "hardlink_enable");
_Static_assert(offsetof(odji_h264_enc_cmd_node_t, r2t_enable) == 36, "r2t_enable");
_Static_assert(offsetof(odji_h264_enc_cmd_node_t, ctx_id_mask_r2t) == 40, "ctx_id_mask_r2t");
_Static_assert(offsetof(odji_h264_enc_cmd_node_t, ctx_id_mask_h264) == 44, "ctx_id_mask_h264");
_Static_assert(offsetof(odji_h264_enc_cmd_node_t, avc_wait_irq_id_mask) == 48, "avc_wait_irq_id_mask");
_Static_assert(offsetof(odji_h264_enc_cmd_node_t, slice_cfg_cnt) == 52, "slice_cfg_cnt");
_Static_assert(offsetof(odji_h264_enc_cmd_node_t, irq_slice_rdy_cnt) == 56, "irq_slice_rdy_cnt");
_Static_assert(offsetof(odji_h264_enc_cmd_node_t, irq_slice_size) == 60, "irq_slice_size");
_Static_assert(offsetof(odji_h264_enc_cmd_node_t, irq_slice_pts) == 128, "irq_slice_pts");
_Static_assert(offsetof(odji_h264_enc_cmd_node_t, irq_status) == 256, "irq_status");
_Static_assert(sizeof(odji_ion_allocation_data_t) == 32, "ion alloc size");
_Static_assert(sizeof(odji_ion_handle_fd_t) == 8, "ion handle fd size");
_Static_assert(sizeof(odji_ion_custom_data_t) == 16, "ion custom outer size");
_Static_assert(sizeof(odji_ion_phys_data_t) == 24, "ion phys inner size");

int main(void)
{
    int failed = 0;
    CHECK(ODJI_AVC_IOCTL_TRACE == 0x610b);
    CHECK(ODJI_AVC_IOCTL_GET_REG_BASE == 0x80086101u);
    CHECK(ODJI_AVC_IOCTL_GET_REG_SIZE == 0x80086102u);
    CHECK(ODJI_AVC_IOCTL_GET_INST_ID == 0x80086103u);
    CHECK(ODJI_AVC_IOCTL_SET_INIT_PAR == 0x40086104u);
    CHECK(ODJI_AVC_IOCTL_RESERVE_CORE == 0x80086105u);
    CHECK(ODJI_AVC_IOCTL_RELEASE_CORE == 0x80086106u);
    CHECK(ODJI_AVC_IOCTL_WAIT_IRQ_NORMAL == 0x80086107u);
    CHECK(ODJI_AVC_IOCTL_WRITE_CHAIN == 0x80086108u);
    CHECK(ODJI_AVC_IOCTL_WAIT_IRQ_WITH_CHAIN == 0xc0086109u);
    CHECK(ODJI_AVC_IOCTL_GET_IRQ_PARAM == 0x8008610au);
    CHECK(ODJI_ION_IOCTL_ALLOC == 0xc0204900u);
    CHECK(ODJI_ION_IOCTL_SHARE == 0xc0084904u);
    CHECK(ODJI_ION_IOCTL_CUSTOM == 0xc0104906u);
    CHECK(ODJI_ION_CUSTOM_GET_PA == 0xc018490au);
    CHECK(odji_ioctl_snapshot_size(ODJI_AVC_IOCTL_SET_INIT_PAR) == 36);
    CHECK(odji_ioctl_snapshot_size(ODJI_AVC_IOCTL_WRITE_CHAIN) == 264);
    CHECK(odji_ioctl_snapshot_size(ODJI_AVC_IOCTL_WAIT_IRQ_WITH_CHAIN) == 264);
    CHECK(odji_ioctl_snapshot_size(ODJI_AVC_IOCTL_TRACE) == 0);
    CHECK(ODJI_CDMA_IOCTL_GET_REG_BASE == 0x80086301u);
    CHECK(ODJI_CDMA_IOCTL_GET_REG_SIZE == 0x80086302u);
    CHECK(ODJI_CDMA_IOCTL_GET_AVC_CHAIN_ADDR == 0x80086309u);
    CHECK(ODJI_CDMA_IOCTL_GET_AVC_CHAIN_SIZE == 0x8008630au);
    CHECK(ODJI_CDMA_IOCTL_RESERVE_AVC_CHAIN == 0x80086311u);
    CHECK(ODJI_CDMA_IOCTL_RELEASE_AVC_CHAIN == 0x80086312u);
    CHECK(ODJI_CDMA_IOCTL_WAIT_IRQ == 0x80086313u);
    CHECK(odji_ioctl_snapshot_size(ODJI_CDMA_IOCTL_GET_REG_BASE) == 8);
    CHECK(odji_ioctl_snapshot_size(ODJI_CDMA_IOCTL_GET_AVC_CHAIN_ADDR) == 8);
    CHECK(odji_ioctl_snapshot_size(ODJI_CDMA_IOCTL_GET_AVC_CHAIN_SIZE) == 4);
    CHECK(odji_ioctl_snapshot_size(ODJI_CDMA_IOCTL_RESERVE_AVC_CHAIN) == 4);
    CHECK(odji_ioctl_snapshot_size(ODJI_CDMA_IOCTL_RELEASE_AVC_CHAIN) == 4);
    CHECK(odji_ioctl_snapshot_size(ODJI_CDMA_IOCTL_WAIT_IRQ) == 4);
    CHECK(odji_ioctl_snapshot_size(0xdeadbeefu) == 0);

    /* Layout sanity via a real initializer. */
    odji_h264_enc_cmd_node_t node;
    memset(&node, 0, sizeof(node));
    node.inst_id = 7;
    node.enc_num = 0x1122334455667788ULL;
    node.irq_slice_size[0] = 10;
    node.irq_slice_size[15] = 160;
    node.irq_slice_pts[0] = 1000;
    node.irq_slice_pts[15] = 9000;
    node.irq_status = 1;
    const unsigned char *p = (const unsigned char *)&node;
    CHECK(p[0] == 7);                  /* inst_id LE */
    CHECK(p[8] == 0x88 && p[15] == 0x11); /* enc_num LE */
    CHECK(p[60] == 10 && p[120] == 0xa0 && p[121] == 0); /* slice_size array */
    CHECK(p[128] == 0xe8 && p[135] == 0 && p[255] == 0); /* pts array */
    CHECK(p[256] == 1);                /* irq_status */

    if (failed) {
        printf("codec_abi host test: %d FAILED\n", failed);
        return 1;
    }
    printf("codec_abi host test: ALL PASS\n");
    return 0;
}
