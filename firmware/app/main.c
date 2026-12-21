#include "board.h"
#include <string.h>
#include "cdc.h"
#include "dab.h"
#include "rtcm.h"
#include "dfu_runtime.h"
#include "si468x.h"
#include "usb_class.h"
#include "usbd_desc.h"

static USBD_HandleTypeDef usbd;

enum {
  PULSE_MS = 150,
  PAUSE_SLOTS = 4,
  RX_BYTES = 64,
  TEST_BYTES = 256 * 1024,
  TEST_CHUNK = 256,
  ACQ_TIMEOUT_MS = 10000,
  SERVICE_TRIES = 20,
  SERVICE_WAIT_MS = 500,
  SERVICE_FIND_MS = 20000,
  SILENCE_MS = 30000,
  DATA_POLL_MS = 5,
  GROUP_HDR = 2,
  GROUP_CRC = 2,
  COUNTER_SHIFT = 4,
  COUNTER_MASK = 15,
  RTCM_QUIT = 'q',
};

static si_status_t si_st;

static void banner(void) {
  cdc_printf("zz-si468x-dab-usb\r\nsi468x: status %d, part %u\r\n", si_st,
             si468x_part_number());
}

/* t: stream a counter pattern (byte i = i & 0xff) to check the link */
static void stream_test(void) {
  uint8_t chunk[TEST_CHUNK];
  for (uint32_t off = 0; off < TEST_BYTES; off += TEST_CHUNK) {
    for (uint32_t i = 0; i < TEST_CHUNK; ++i)
      chunk[i] = off + i;
    uint32_t done = 0;
    while (done < TEST_CHUNK) {
      if (!cdc_dtr())
        return;
      done += cdc_write(chunk + done, TEST_CHUNK - done);
      dfu_runtime_poll();
    }
  }
}

static dab_service_list_t services;

/* d: tune 5C, wait for the ensemble, list services */
static void dab_scan(uint8_t index) {
  si_status_t s = dab_init();
  if (s == SI_OK)
    s = dab_tune(index);
  cdc_printf("tune %s: %d\r\n", dab_channels[index].name, s);
  if (s != SI_OK)
    return;
  s = dab_wait_acquired(ACQ_TIMEOUT_MS);
  dab_status_t st;
  dab_status(&st);
  cdc_printf("acq %d valid %d rssi %d snr %d cnr %u fic %u%% fibErr %u f %u\r\n",
             s == SI_OK, st.valid, st.rssi, st.snr, st.cnr, st.fic_quality,
             st.fib_errors, (unsigned)st.freq_khz);
  if (s != SI_OK)
    return;
  uint16_t eid;
  char label[DAB_LABEL_BYTES + 1];
  if (dab_ensemble(&eid, label) == SI_OK)
    cdc_printf("ensemble %04x \"%s\"\r\n", eid, label);
  /* service list arrives shortly after acquisition */
  for (int i = 0; i < SERVICE_TRIES; ++i) {
    HAL_Delay(SERVICE_WAIT_MS);
    dfu_runtime_poll();
    if (dab_services(&services) == SI_OK && services.count)
      break;
  }
  for (int i = 0; i < services.count; ++i) {
    const dab_service_t *v = &services.svc[i];
    cdc_printf("%08x %s \"%s\"", (unsigned)v->id, v->is_data ? "D" : "A", v->label);
    for (int c = 0; c < v->num_comp; ++c)
      cdc_printf(" [%04x %02x %02x]", v->comp[c].id, v->comp[c].info,
                 v->comp[c].flags);
    cdc_printf("\r\n");
  }
  cdc_printf("%d services\r\n", services.count);
}

static rtcm_parser_t rtcm;

static void rtcm_out(const uint8_t *f, uint32_t n) {
  uint32_t done = 0;
  while (done < n && cdc_dtr()) {
    done += cdc_write(f + done, n - done);
    dfu_runtime_poll();
  }
}

/* Tune, find the PPP-RTK service and start it; SI_OK when running */
static si_status_t rtcm_setup(void) {
  si_status_t s = dab_init();
  if (s == SI_OK)
    s = dab_tune(DAB_CHANNEL_5C);
  if (s == SI_OK)
    s = dab_wait_acquired(ACQ_TIMEOUT_MS);
  if (s != SI_OK)
    return s;
  uint32_t t0 = HAL_GetTick();
  for (;;) {
    dfu_runtime_poll();
    if (dab_services(&services) == SI_OK)
      for (int i = 0; i < services.count; ++i)
        if (services.svc[i].id == DAB_SID_PPPRTK && services.svc[i].num_comp)
          return dab_start_data(DAB_SID_PPPRTK, services.svc[i].comp[0].id);
    if (HAL_GetTick() - t0 > SERVICE_FIND_MS)
      return SI_ERR_STATE;
    HAL_Delay(SERVICE_WAIT_MS);
  }
}

/* r: raw RTCM 3 frames on the port until DTR drops or q is received */
static void rtcm_stream(void) {
  memset(&rtcm, 0, sizeof rtcm);
  if (rtcm_setup() != SI_OK)
    return;
  uint32_t last = HAL_GetTick(), gaps = 0;
  uint32_t counter = COUNTER_MASK + 1;
  while (cdc_dtr()) {
    dfu_runtime_poll();
    uint8_t c;
    if (cdc_read(&c, 1) && c == RTCM_QUIT)
      break;
    int ready = 0;
    if (dab_data_ready(&ready) != SI_OK)
      break;
    if (!ready) {
      HAL_Delay(DATA_POLL_MS);
    } else {
      dab_data_t d;
      do {
        if (dab_data_read(&d) != SI_OK)
          return;
        if (d.len < GROUP_HDR + GROUP_CRC)
          continue;
        uint32_t cnt = d.payload[1] >> COUNTER_SHIFT;
        if (counter <= COUNTER_MASK && cnt != ((counter + 1) & COUNTER_MASK)) {
          ++gaps;
          rtcm_reset(&rtcm);
        }
        counter = cnt;
        uint32_t before = rtcm.frames;
        rtcm_feed(&rtcm, d.payload + GROUP_HDR,
                  d.len - GROUP_HDR - GROUP_CRC, rtcm_out);
        if (rtcm.frames != before)
          last = HAL_GetTick();
      } while (d.remaining);
    }
    if (HAL_GetTick() - last > SILENCE_MS) {
      if (rtcm_setup() != SI_OK)
        return;
      last = HAL_GetTick();
      counter = COUNTER_MASK + 1;
      rtcm_reset(&rtcm);
    }
  }
  cdc_printf("\r\nrtcm: %u frames, %u skipped, %u gaps\r\n",
             (unsigned)rtcm.frames, (unsigned)rtcm.skipped, (unsigned)gaps);
}

/* Green solid = ok, red = n pulses for status n */
static void show(si_status_t st) {
  if (st == SI_OK) {
    led(LED_GREEN, 1);
    led(LED_RED, 0);
    return;
  }
  uint32_t slot = HAL_GetTick() / PULSE_MS % (2 * st + PAUSE_SLOTS);
  led(LED_GREEN, 0);
  led(LED_RED, slot < 2 * st && !(slot & 1));
}

int main(void) {
  HAL_Init();
  clock_init();
  led_init();

  USBD_Init(&usbd, &USB_Desc, 0);
  usb_class_register(&usbd);
  USBD_Start(&usbd);

  si_st = si468x_start();
  int was_dtr = 0;
  for (;;) {
    dfu_runtime_poll();
    show(si_st);

    int dtr = cdc_dtr();
    if (dtr && !was_dtr)
      banner();
    was_dtr = dtr;

    uint8_t buf[RX_BYTES];
    uint32_t n = cdc_read(buf, sizeof buf);
    for (uint32_t i = 0; i < n; ++i) {
      if (buf[i] == 'v')
        banner();
      else if (buf[i] == 't')
        stream_test();
      else if (buf[i] == 'r')
        rtcm_stream();
      else if (buf[i] == 'd')
        dab_scan(DAB_CHANNEL_5C);
      else
        cdc_write(&buf[i], 1); // echo
    }
  }
}
