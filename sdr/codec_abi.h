/*
 * codec_abi.h — byte-exact N3 `/dev/codec-h264e` and legacy ION ioctl ABI.
 *
 * Verified from the N3 01.00.1300 `codec_h264e_e3t.ko` DWARF debug info and
 * userspace callers (`lib264_drv.so`, `libvenc_util.so`, `libion.so`).  The
 * 01.00.0900 module has identical structure sizes/offsets and ioctl commands.
 *
 * Original code (MIT).  Host and device independent: only stdint/stddef.
 */
#ifndef ODJI_CODEC_ABI_H
#define ODJI_CODEC_ABI_H

#include <stdint.h>
#include <stddef.h>

#define ODJI_IOCTL_SNAPSHOT_MAX 264u

/* /dev/codec-h264e (avcenc_ioctl) raw request numbers.  The encoded _IOC
 * size field is 8 for all commands except 0x610b, not the real copy size. */
#define ODJI_AVC_IOCTL_TRACE                 0x0000610bu
#define ODJI_AVC_IOCTL_GET_REG_BASE          0x80086101u /* copy_to_user 8 B  */
#define ODJI_AVC_IOCTL_GET_REG_SIZE          0x80086102u /* copy_to_user 4 B  */
#define ODJI_AVC_IOCTL_GET_INST_ID           0x80086103u /* copy_to_user 4 B  */
#define ODJI_AVC_IOCTL_SET_INIT_PAR          0x40086104u /* copy_from_user 36 */
#define ODJI_AVC_IOCTL_RESERVE_CORE          0x80086105u /* u32 in/out        */
#define ODJI_AVC_IOCTL_RELEASE_CORE          0x80086106u /* u32 in            */
#define ODJI_AVC_IOCTL_WAIT_IRQ_NORMAL       0x80086107u /* u32 in/out        */
#define ODJI_AVC_IOCTL_WRITE_CHAIN           0x80086108u /* copy_from 264 B   */
#define ODJI_AVC_IOCTL_WAIT_IRQ_WITH_CHAIN   0xc0086109u /* copy in/out 264 B */
#define ODJI_AVC_IOCTL_GET_IRQ_PARAM         0x8008610au /* copy_to_user 264  */

/* Legacy Android 9 ION (/dev/ion).  No /dev/dma_heap or /dev/dma-buf on N3. */
#define ODJI_ION_IOCTL_FREE                  0xc0044901u /* int handle         */
#define ODJI_ION_IOCTL_ALLOC                 0xc0204900u /* 32-byte alloc data */
#define ODJI_ION_IOCTL_SHARE                 0xc0084904u /* 8-byte handle/fd   */
#define ODJI_ION_IOCTL_IMPORT                0xc0084905u /* 8-byte handle/fd   */
#define ODJI_ION_IOCTL_MAP                   0xc0084902u /* 8-byte handle/fd   */
#define ODJI_ION_IOCTL_SYNC_FD               0xc0084907u /* 8-byte handle/fd   */
#define ODJI_ION_IOCTL_ALLOC_FD              0xc0184900u /* 24-byte alloc_fd   */
#define ODJI_ION_IOCTL_CUSTOM                0xc0104906u /* 16-byte custom     */
#define ODJI_ION_CUSTOM_GET_PA               0xc018490au /* 24-byte inner data */

/* enc_init_par_t (DWARF: 36 bytes, natural alignment 4). */
typedef struct odji_enc_init_par {
    uint32_t enc_width;               /* +0x00 */
    uint32_t enc_height;              /* +0x04 */
    uint32_t frame_rate;              /* +0x08 */
    uint32_t slice_cfg_cnt;           /* +0x0c */
    uint32_t cfg_num_each_task;       /* +0x10 */
    uint32_t odd_even_mode;           /* +0x14 */
    uint32_t drv_work_mode;           /* +0x18: <100 offline, 100/101 hardlink, 200 linesync */
    uint32_t dvfs_enable;             /* +0x1c */
    uint8_t  slice_rdy_check_enable;  /* +0x20: _Bool */
    uint8_t  reserved[3];             /* +0x21..0x23 padding */
} odji_enc_init_par_t;

/* h264_enc_cmd_node_t (DWARF: 264 = 0x108 bytes, natural alignment 8). */
typedef struct odji_h264_enc_cmd_node {
    uint32_t inst_id;                 /* +0x00 */
    uint32_t reserved0;               /* +0x04 padding */
    uint64_t enc_num;                 /* +0x08 */
    uint64_t send_otc_us;             /* +0x10 */
    uint64_t process_oct_us;          /* +0x18 */
    uint32_t hardlink_enable;         /* +0x20 */
    uint32_t r2t_enable;              /* +0x24 */
    uint32_t ctx_id_mask_r2t;         /* +0x28 */
    uint32_t ctx_id_mask_h264;        /* +0x2c */
    uint32_t avc_wait_irq_id_mask;    /* +0x30 */
    uint32_t slice_cfg_cnt;           /* +0x34 */
    uint32_t irq_slice_rdy_cnt;       /* +0x38 */
    uint32_t irq_slice_size[16];      /* +0x3c..0x7b (64 B) */
    uint32_t reserved1;               /* +0x7c padding to 8-byte alignment */
    uint64_t irq_slice_pts[16];       /* +0x80..0xff (128 B) */
    uint32_t irq_status;              /* +0x100 */
    uint32_t reserved2;               /* +0x104 padding */
} odji_h264_enc_cmd_node_t;

/* ION allocation request (`ion_alloc`, 32 bytes). */
typedef struct odji_ion_allocation_data {
    uint64_t len;                     /* +0x00 */
    uint64_t align;                   /* +0x08 */
    uint32_t heap_id_mask;            /* +0x10 */
    uint32_t flags;                   /* +0x14 */
    int32_t  handle;                  /* +0x18 */
    uint32_t reserved;                /* +0x1c */
} odji_ion_allocation_data_t;

/* ION share/import/map/sync argument (8 bytes). */
typedef struct odji_ion_handle_fd {
    uint32_t handle;                  /* +0x00 */
    int32_t  fd;                      /* +0x04 */
} odji_ion_handle_fd_t;

/* ION_IOC_CUSTOM outer argument (16 bytes; +4 is padding). */
typedef struct odji_ion_custom_data {
    uint32_t cmd;                     /* +0x00 */
    uint32_t reserved;                /* +0x04 */
    uint64_t arg;                     /* +0x08 pointer */
} odji_ion_custom_data_t;

/* DJI custom command 0xc018490a inner argument (24 bytes). */
typedef struct odji_ion_phys_data {
    uint32_t share_fd;                /* +0x00 input: ion_share fd */
    uint32_t reserved0;               /* +0x04 */
    uint64_t phys_addr;               /* +0x08 output: physical address */
    uint64_t reserved1;               /* +0x10 */
} odji_ion_phys_data_t;

/* Snapshot length for a recognized ioctl; 0 = do not dereference arg. */
static inline uint32_t odji_ioctl_snapshot_size(uint32_t req)
{
    switch (req) {
    case ODJI_AVC_IOCTL_TRACE:               return 0;
    case ODJI_AVC_IOCTL_GET_REG_BASE:        return 8;
    case ODJI_AVC_IOCTL_GET_REG_SIZE:        return 4;
    case ODJI_AVC_IOCTL_GET_INST_ID:         return 4;
    case ODJI_AVC_IOCTL_SET_INIT_PAR:        return 36;
    case ODJI_AVC_IOCTL_RESERVE_CORE:        return 4;
    case ODJI_AVC_IOCTL_RELEASE_CORE:        return 4;
    case ODJI_AVC_IOCTL_WAIT_IRQ_NORMAL:     return 4;
    case ODJI_AVC_IOCTL_WRITE_CHAIN:         return 264;
    case ODJI_AVC_IOCTL_WAIT_IRQ_WITH_CHAIN: return 264;
    case ODJI_AVC_IOCTL_GET_IRQ_PARAM:       return 264;
    case ODJI_ION_IOCTL_FREE:                return 4;
    case ODJI_ION_IOCTL_ALLOC:               return 32;
    case ODJI_ION_IOCTL_SHARE:               return 8;
    case ODJI_ION_IOCTL_IMPORT:              return 8;
    case ODJI_ION_IOCTL_MAP:                 return 8;
    case ODJI_ION_IOCTL_SYNC_FD:             return 8;
    case ODJI_ION_IOCTL_ALLOC_FD:            return 24;
    case ODJI_ION_IOCTL_CUSTOM:              return 16;
    default:                                 return 0;
    }
}

#endif /* ODJI_CODEC_ABI_H */
