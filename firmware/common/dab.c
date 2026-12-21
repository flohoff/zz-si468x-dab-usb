/* SPDX-License-Identifier: CC0-1.0 */
#include "dab.h"
#include "board.h"
#include <string.h>

enum {
  CMD_DAB_TUNE_FREQ = 0xB0,
  CMD_DAB_DIGRAD_STATUS = 0xB2,
  CMD_DAB_GET_ENSEMBLE_INFO = 0xB4,
  CMD_DAB_SET_FREQ_LIST = 0xB8,
  CMD_GET_DIGITAL_SERVICE_LIST = 0x80,
  CMD_START_DIGITAL_SERVICE = 0x81,
  CMD_GET_DIGITAL_SERVICE_DATA = 0x84,
  PROP_DIGITAL_SERVICE_INT_SOURCE = 0x8100,
  DSRVPCKTINT_EN = 1,
  SERTYPE_DATA = 1,
  DATA_ACK = 1,
  STATUS0_DSRVINT = 0x10,
  DS_HDR = 24,
  DS_BUFF_COUNT = 5,
  DS_BYTE_COUNT = 18,
  PROP_DAB_TUNE_FE_VARM = 0x1710,
  PROP_DAB_TUNE_FE_VARB = 0x1711,
  PROP_DAB_TUNE_FE_CFG = 0x1712,
  FE_CFG_VHFSW = 0x0001, /* front end switch closed, VHFCAPS = 0 */
  DIGRAD_ACK = 1 << 3,
  DIGRAD_STC_ACK = 1 << 0,
  TUNE_AUTO_INJECTION = 0,
  TUNE_AUTO_ANTCAP = 0,
  TUNE_TIMEOUT_MS = 3000,
  /* DIGRAD_STATUS reply, rx[0] = STATUS0 */
  DG_FLAGS = 5,
  DG_FLAG_VALID = 1 << 0,
  DG_FLAG_ACQ = 1 << 2,
  DG_FLAG_FICERR = 1 << 3,
  DG_RSSI = 6,
  DG_SNR = 7,
  DG_FIC_QUALITY = 8,
  DG_CNR = 9,
  DG_FIB_ERRORS = 10,
  DG_FREQ = 12,
  DG_INDEX = 16,
  DG_LEN = 23,
  /* ensemble info reply */
  EN_EID = 4,
  EN_LABEL = 6,
  EN_LEN = 26,
  /* service list reply: list size at 4, header 8 bytes, services at 12 */
  SL_VERSION = 6,
  SL_COUNT = 8,
  SL_FIRST = 12,
  SL_SERVICE_BYTES = 24,
  SL_COMPONENT_BYTES = 4,
  SL_LABEL = 8,
  SL_INFO1 = 4,
  SL_INFO2 = 5,
  SL_NUM_COMP_MASK = 0x0F,
  SL_BUF = 2056,
  ACQ_POLL_MS = 100,
};

/* Band III, EN 50248 */
const dab_channel_t dab_channels[DAB_CHANNELS] = {
    {"5A", 174928},  {"5B", 176640},  {"5C", 178352},  {"5D", 180064},
    {"6A", 181936},  {"6B", 183648},  {"6C", 185360},  {"6D", 187072},
    {"7A", 188928},  {"7B", 190640},  {"7C", 192352},  {"7D", 194064},
    {"8A", 195936},  {"8B", 197648},  {"8C", 199360},  {"8D", 201072},
    {"9A", 202928},  {"9B", 204640},  {"9C", 206352},  {"9D", 208064},
    {"10A", 209936}, {"10B", 211648}, {"10C", 213360}, {"10D", 215072},
    {"11A", 216928}, {"11B", 218640}, {"11C", 220352}, {"11D", 222064},
    {"12A", 223936}, {"12B", 225648}, {"12C", 227360}, {"12D", 229072},
    {"13A", 230784}, {"13B", 232496}, {"13C", 234208}, {"13D", 235776},
    {"13E", 237488}, {"13F", 239200},
};

static uint16_t fe_varm = 0xF7A0, fe_varb = 0x01E0; /* reference board */

static uint32_t le32(const uint8_t *p) {
  return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

static si_status_t apply_front_end(void) {
  si_status_t s = si468x_set_property(PROP_DAB_TUNE_FE_VARM, fe_varm);
  if (s == SI_OK)
    s = si468x_set_property(PROP_DAB_TUNE_FE_VARB, fe_varb);
  if (s == SI_OK)
    s = si468x_set_property(PROP_DAB_TUNE_FE_CFG, FE_CFG_VHFSW);
  return s;
}

void dab_set_front_end(uint16_t varm, uint16_t varb) {
  fe_varm = varm;
  fe_varb = varb;
}

int dab_channel_by_name(const char *name) {
  for (int i = 0; i < DAB_CHANNELS; ++i) {
    const char *a = name, *b = dab_channels[i].name;
    while (*a && *b && (*a | 0x20) == (*b | 0x20))
      ++a, ++b;
    if (!*a && !*b)
      return i;
  }
  return -1;
}

si_status_t dab_init(void) {
  uint8_t tx[4 + 4 * DAB_CHANNELS] = {CMD_DAB_SET_FREQ_LIST, DAB_CHANNELS, 0,
                                      0};
  for (int i = 0; i < DAB_CHANNELS; ++i) {
    uint32_t f = dab_channels[i].khz;
    tx[4 + 4 * i] = f;
    tx[5 + 4 * i] = f >> 8;
    tx[6 + 4 * i] = f >> 16;
    tx[7 + 4 * i] = f >> 24;
  }
  si_status_t s = si468x_command(tx, sizeof tx, 0, 0);
  return s == SI_OK ? apply_front_end() : s;
}

si_status_t dab_tune(uint8_t index) {
  if (index >= DAB_CHANNELS)
    return SI_ERR_CMD;
  si_status_t s = apply_front_end(); /* takes effect on tune */
  if (s != SI_OK)
    return s;
  uint8_t tx[6] = {CMD_DAB_TUNE_FREQ, TUNE_AUTO_INJECTION, index, 0,
                   TUNE_AUTO_ANTCAP,  0};
  s = si468x_command(tx, sizeof tx, 0, 0);
  if (s != SI_OK)
    return s;
  s = si468x_wait_stc(TUNE_TIMEOUT_MS);
  uint8_t ack[2] = {CMD_DAB_DIGRAD_STATUS, DIGRAD_ACK | DIGRAD_STC_ACK};
  uint8_t rx[DG_LEN];
  si468x_command(ack, sizeof ack, rx, sizeof rx); /* clear STC */
  return s;
}

si_status_t dab_status(dab_status_t *st) {
  uint8_t tx[2] = {CMD_DAB_DIGRAD_STATUS, 0}, rx[DG_LEN];
  si_status_t s = si468x_command(tx, sizeof tx, rx, sizeof rx);
  if (s != SI_OK)
    return s;
  st->valid = !!(rx[DG_FLAGS] & DG_FLAG_VALID);
  st->acquired = !!(rx[DG_FLAGS] & DG_FLAG_ACQ);
  st->fic_error = !!(rx[DG_FLAGS] & DG_FLAG_FICERR);
  st->rssi = (int8_t)rx[DG_RSSI];
  st->snr = (int8_t)rx[DG_SNR];
  st->fic_quality = rx[DG_FIC_QUALITY];
  st->cnr = rx[DG_CNR];
  st->fib_errors = rx[DG_FIB_ERRORS] | rx[DG_FIB_ERRORS + 1] << 8;
  st->freq_khz = le32(&rx[DG_FREQ]);
  st->index = rx[DG_INDEX];
  return SI_OK;
}

si_status_t dab_wait_acquired(uint32_t timeout_ms) {
  uint32_t t0 = HAL_GetTick();
  for (;;) {
    dab_status_t st;
    si_status_t s = dab_status(&st);
    if (s != SI_OK)
      return s;
    if (st.acquired)
      return SI_OK;
    if (HAL_GetTick() - t0 > timeout_ms)
      return SI_ERR_CTS;
    HAL_Delay(ACQ_POLL_MS);
  }
}

si_status_t dab_ensemble(uint16_t *eid, char label[DAB_LABEL_BYTES + 1]) {
  uint8_t tx[2] = {CMD_DAB_GET_ENSEMBLE_INFO, 0}, rx[EN_LEN];
  si_status_t s = si468x_command(tx, sizeof tx, rx, sizeof rx);
  if (s != SI_OK)
    return s;
  *eid = rx[EN_EID] | rx[EN_EID + 1] << 8;
  memcpy(label, &rx[EN_LABEL], DAB_LABEL_BYTES);
  label[DAB_LABEL_BYTES] = 0;
  return SI_OK;
}

si_status_t dab_services(dab_service_list_t *list) {
  static uint8_t rx[SL_BUF];
  uint8_t tx[2] = {CMD_GET_DIGITAL_SERVICE_LIST, 0};
  si_status_t s = si468x_command(tx, sizeof tx, rx, sizeof rx);
  if (s != SI_OK)
    return s;

  memset(list, 0, sizeof *list);
  list->version = rx[SL_VERSION] | rx[SL_VERSION + 1] << 8;
  uint32_t n = rx[SL_COUNT];
  uint32_t pos = SL_FIRST;
  for (uint32_t i = 0; i < n && pos + SL_SERVICE_BYTES <= sizeof rx; ++i) {
    const uint8_t *p = &rx[pos];
    uint32_t ncomp = p[SL_INFO2] & SL_NUM_COMP_MASK;
    pos += SL_SERVICE_BYTES + ncomp * SL_COMPONENT_BYTES;
    if (pos > sizeof rx || list->count >= DAB_MAX_SERVICES)
      break;
    dab_service_t *sv = &list->svc[list->count++];
    sv->id = le32(p);
    sv->is_data = p[SL_INFO1] & 1;
    memcpy(sv->label, &p[SL_LABEL], DAB_LABEL_BYTES);
    sv->label[DAB_LABEL_BYTES] = 0;
    sv->num_comp = ncomp < DAB_MAX_COMPONENTS ? ncomp : DAB_MAX_COMPONENTS;
    for (uint32_t c = 0; c < sv->num_comp; ++c) {
      const uint8_t *q = p + SL_SERVICE_BYTES + c * SL_COMPONENT_BYTES;
      sv->comp[c].id = q[0] | q[1] << 8;
      sv->comp[c].info = q[2];
      sv->comp[c].flags = q[3];
    }
  }
  return SI_OK;
}

si_status_t dab_start_data(uint32_t sid, uint32_t comp) {
  si_status_t s =
      si468x_set_property(PROP_DIGITAL_SERVICE_INT_SOURCE, DSRVPCKTINT_EN);
  if (s != SI_OK)
    return s;
  uint8_t tx[12] = {CMD_START_DIGITAL_SERVICE, SERTYPE_DATA, 0, 0};
  for (int i = 0; i < 4; ++i) {
    tx[4 + i] = sid >> (8 * i);
    tx[8 + i] = comp >> (8 * i);
  }
  return si468x_command(tx, sizeof tx, 0, 0);
}

si_status_t dab_data_ready(int *ready) {
  uint8_t st[4];
  si468x_read_reply(st, sizeof st);
  if (st[0] & 0x40)
    return SI_ERR_CMD;
  *ready = !!(st[0] & STATUS0_DSRVINT);
  return SI_OK;
}

si_status_t dab_data_read(dab_data_t *d) {
  static uint8_t buf[DS_HDR + DAB_DATA_MAX];
  uint8_t tx[2] = {CMD_GET_DIGITAL_SERVICE_DATA, DATA_ACK};
  si_status_t s = si468x_command(tx, sizeof tx, buf, DS_HDR);
  if (s != SI_OK)
    return s;
  uint32_t n = buf[DS_BYTE_COUNT] | buf[DS_BYTE_COUNT + 1] << 8;
  if (n > DAB_DATA_MAX)
    n = DAB_DATA_MAX;
  d->remaining = buf[DS_BUFF_COUNT];
  d->len = n;
  if (n) /* second read: header plus payload */
    si468x_read_reply(buf, DS_HDR + n);
  d->payload = buf + DS_HDR;
  return SI_OK;
}
