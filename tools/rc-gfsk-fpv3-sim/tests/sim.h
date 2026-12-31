/* sim.h -- interface between the host simulator driver and the hardware mock. */
#ifndef SIM_H
#define SIM_H

#include <stdint.h>
#include <stdbool.h>

#define SIM_MAX_FRAMES 512
#define SIM_MAX_PAYLOAD 252

typedef struct {
    uint8_t  freq;                 /* FREQUENCY register value (MHz-2400) */
    uint8_t  rssi;                 /* negative dBm magnitude, e.g. 55 */
    uint16_t plen;
    uint8_t  payload[SIM_MAX_PAYLOAD];
    uint16_t crc;                  /* value the RADIO would report */
    bool     crc_ok;
} sim_frame_t;

void sim_reset(void);
void sim_load_frame(const sim_frame_t *f);
bool sim_next_frame(sim_frame_t *out);
void sim_capture_write(const uint8_t *data, uint32_t len);
const uint8_t *sim_capture_data(uint32_t *len);
void sim_note_freq(uint8_t freq);
void sim_note_led(uint8_t mask);

#endif
