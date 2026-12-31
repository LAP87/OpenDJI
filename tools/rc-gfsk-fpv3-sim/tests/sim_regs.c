/* sim_regs.c -- host-build storage for the direct nRF peripheral registers
 * used by sim_start(), the GPIOTE edge decoder and the CRSF UARTE1 path.
 * The real target still uses nrf52840.h's normal memory-mapped REG32. */
#include <stdint.h>

static uint8_t s_periph[0x100000];   /* 0x40000000..0x400FFFFF */
static uint8_t s_gpio[0x1000];       /* 0x50000000..0x50000FFF */
static uint8_t s_core[0x1000];       /* 0xE000E000..0xE000EFFF (NVIC/SCB) */
static uint32_t s_unknown;

static uint8_t *sim_byte_ptr(uintptr_t a)
{
    if (a >= 0x40000000u && a < 0x40100000u) return &s_periph[a - 0x40000000u];
    if (a >= 0x50000000u && a < 0x50001000u) return &s_gpio[a - 0x50000000u];
    if (a >= 0xE000E000u && a < 0xE000F000u) return &s_core[a - 0xE000E000u];
    return (uint8_t *)&s_unknown;
}

volatile uint32_t *sim_reg32_ptr(uintptr_t a) { return (volatile uint32_t *)sim_byte_ptr(a); }
volatile uint16_t *sim_reg16_ptr(uintptr_t a) { return (volatile uint16_t *)sim_byte_ptr(a); }
volatile uint8_t  *sim_reg8_ptr(uintptr_t a)  { return (volatile uint8_t *)sim_byte_ptr(a); }
