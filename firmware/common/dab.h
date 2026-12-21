/* SPDX-License-Identifier: CC0-1.0 */
#ifndef DAB_H
#define DAB_H

#include "si468x.h"
#include <stdint.h>

enum {
  DAB_CHANNELS = 38,
  DAB_MAX_SERVICES = 32,
  DAB_MAX_COMPONENTS = 4,
  DAB_LABEL_BYTES = 16,
  DAB_CHANNEL_5C = 2,
  DAB_DATA_MAX = 2048,
  DAB_SID_PPPRTK = 0xE0D210BC, /* PPP-RTK-AdV, SAPOS */
};

typedef struct {
  const char *name;
  uint32_t khz;
} dab_channel_t;

extern const dab_channel_t dab_channels[DAB_CHANNELS];

typedef struct {
  uint8_t valid, acquired, fic_error;
  int8_t rssi, snr;
  uint8_t fic_quality, cnr;
  uint16_t fib_errors;
  uint32_t freq_khz;
  uint8_t index;
} dab_status_t;

typedef struct {
  uint16_t id;     /* TMID[15:14], rest depends on TMID */
  uint8_t info;    /* ASCTy/DSCTy[7:2], P/S[1], CA[0] */
  uint8_t flags;
} dab_component_t;

typedef struct {
  uint32_t id;
  char label[DAB_LABEL_BYTES + 1];
  uint8_t is_data, num_comp;
  dab_component_t comp[DAB_MAX_COMPONENTS];
} dab_service_t;

typedef struct {
  uint16_t version;
  uint8_t count;
  dab_service_t svc[DAB_MAX_SERVICES];
} dab_service_list_t;

/* Front end varactor, board specific (AN649 DAB_TUNE_FE_VARM/VARB) */
void dab_set_front_end(uint16_t varm, uint16_t varb);

/* Frequency list + front end properties, call once after boot */
si_status_t dab_init(void);

/* Tune to a channel index and wait for STC (not for ensemble acquisition) */
si_status_t dab_tune(uint8_t index);

si_status_t dab_status(dab_status_t *st);

/* Wait until the ensemble is acquired */
si_status_t dab_wait_acquired(uint32_t timeout_ms);

si_status_t dab_ensemble(uint16_t *eid, char label[DAB_LABEL_BYTES + 1]);
si_status_t dab_services(dab_service_list_t *list);

typedef struct {
  uint8_t remaining;
  uint16_t len;
  const uint8_t *payload; /* valid until the next call */
} dab_data_t;

/* Enables data packet interrupts and starts a data service */
si_status_t dab_start_data(uint32_t service_id, uint32_t comp_id);

/* DSRVINT: a data buffer is waiting */
si_status_t dab_data_ready(int *ready);

si_status_t dab_data_read(dab_data_t *d);

/* Channel index by label like "5C", -1 if unknown */
int dab_channel_by_name(const char *name);

#endif
