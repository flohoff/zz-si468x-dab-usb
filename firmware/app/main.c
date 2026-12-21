/* SPDX-License-Identifier: CC0-1.0 */
#include "board.h"
#include <string.h>
#include "cdc.h"
#include "dab.h"
#include "nmea.h"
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
  RETRY_MS = 2000,
  STATUS_MS = 250,
  NMEA_MS = 5000,
  NMEA_MAX = 128,
  ERR_PULSE_MS = 120,
  FRAME_BLINK_MS = 1000,
  FRAME_TIMEOUT_MS = 5000,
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

/* Raw RTCM task: runs from boot, r toggles it (off = debug commands) */
static struct {
  int on, running, locked, got_frame;
  uint32_t last, frame_at, nmea_at, retry_at, gaps, counter, status_at, err_until, fib_errors;
  dab_status_t st;
} rt = {.on = 1, .counter = COUNTER_MASK + 1};

static void rtcm_error(void) { rt.err_until = HAL_GetTick() + ERR_PULSE_MS; }

/* Lock and FIC error state, polled */
static void rtcm_status(void) {
  rt.status_at = HAL_GetTick();
  dab_status_t st;
  if (dab_status(&st) != SI_OK)
    return;
  rt.locked = st.acquired;
  if (st.fic_error || st.fib_errors > rt.fib_errors)
    rtcm_error();
  rt.fib_errors = st.fib_errors;
  rt.st = st;
}

/* $PZZD,DAB,lock,rssi,snr,cnr,fic%,fibErr,frames,skipped,gaps*CS */
static void nmea_send(void) {
  char body[NMEA_MAX], line[NMEA_MAX];
  rt.nmea_at = HAL_GetTick();
  cdc_format(body, sizeof body, "PZZD,DAB,%d,%d,%d,%u,%u,%u,%u,%u,%u",
             rt.locked, rt.st.rssi, rt.st.snr, rt.st.cnr, rt.st.fic_quality,
             rt.st.fib_errors, (unsigned)rtcm.frames, (unsigned)rtcm.skipped,
             (unsigned)rt.gaps);
  uint32_t n = nmea_wrap(line, sizeof line, body);
  if (n && cdc_free() >= n) /* never split between RTCM frames */
    cdc_write(line, n);
}

static void rtcm_restart(void) {
  rt.running = 0;
  rt.got_frame = 0;
  rt.locked = 0;
  rt.retry_at = 0;
}

static void rtcm_poll(void) {
  if (!rt.running) {
    if (HAL_GetTick() < rt.retry_at)
      return;
    led(LED_RED, 1);
    led(LED_YELLOW, 0);
    if (rtcm_setup() != SI_OK) {
      rt.retry_at = HAL_GetTick() + RETRY_MS;
      return;
    }
    rt.running = 1;
    rt.fib_errors = 0;
    rtcm_status();
    rt.last = HAL_GetTick();
    rt.counter = COUNTER_MASK + 1;
    rtcm_reset(&rtcm);
  }
  int ready = 0;
  if (dab_data_ready(&ready) != SI_OK) {
    rtcm_restart();
    return;
  }
  if (ready) {
    dab_data_t d;
    do {
      if (dab_data_read(&d) != SI_OK) {
        rtcm_restart();
        return;
      }
      if (d.len < GROUP_HDR + GROUP_CRC)
        continue;
      uint32_t cnt = d.payload[1] >> COUNTER_SHIFT;
      if (rt.counter <= COUNTER_MASK &&
          cnt != ((rt.counter + 1) & COUNTER_MASK)) {
        ++rt.gaps;
        rtcm_error();
        rtcm_reset(&rtcm);
      }
      rt.counter = cnt;
      uint32_t before = rtcm.frames;
      rtcm_feed(&rtcm, d.payload + GROUP_HDR, d.len - GROUP_HDR - GROUP_CRC,
                rtcm_out);
      if (rtcm.frames != before) {
        rt.last = rt.frame_at = HAL_GetTick();
        rt.got_frame = 1;
      }
    } while (d.remaining);
  } else {
    HAL_Delay(DATA_POLL_MS);
  }
  if (HAL_GetTick() - rt.status_at >= STATUS_MS)
    rtcm_status();
  if (HAL_GetTick() - rt.nmea_at >= NMEA_MS)
    nmea_send();
  if (HAL_GetTick() - rt.last > SILENCE_MS)
    rtcm_restart();
}

static void rtcm_stats(void) {
  cdc_printf("rtcm: %u frames, %u skipped, %u gaps\r\n",
             (unsigned)rtcm.frames, (unsigned)rtcm.skipped,
             (unsigned)rt.gaps);
  cdc_printf("lock %d rssi %d snr %d cnr %u fic %u%% fibErr %u\r\n",
             rt.locked, rt.st.rssi, rt.st.snr, rt.st.cnr, rt.st.fic_quality,
             rt.st.fib_errors);
}

/* Boot failed: red pulses n times for status n.
   Else green solid; red solid until locked on the ensemble, short pulse on
   FIC errors / lost data; yellow flashes slowly while RTCM frames arrive, off after 5 s without. */
static void show(si_status_t st) {
  if (st != SI_OK) {
    uint32_t slot = HAL_GetTick() / PULSE_MS % (2 * st + PAUSE_SLOTS);
    led(LED_GREEN, 0);
    led(LED_RED, slot < 2 * st && !(slot & 1));
    return;
  }
  led(LED_GREEN, 1);
  uint32_t now = HAL_GetTick();
  if (rt.on) {
    led(LED_RED, !rt.locked || now < rt.err_until);
    int flash = rt.got_frame && now - rt.frame_at < FRAME_TIMEOUT_MS;
    led(LED_YELLOW, flash && now / FRAME_BLINK_MS & 1);
  } else {
    led(LED_RED, 0);
    led(LED_YELLOW, 0);
  }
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

    uint8_t buf[RX_BYTES];
    uint32_t n = cdc_read(buf, sizeof buf);
    for (uint32_t i = 0; i < n; ++i) {
      uint8_t c = buf[i];
      if (c == 'r') {
        rt.on = !rt.on;
        if (rt.on)
          rtcm_restart();
        else {
          rtcm_stats();
          cdc_printf("debug: v t d, r = raw RTCM\r\n");
        }
      } else if (!rt.on) {
        if (c == 'v')
          banner();
        else if (c == 't')
          stream_test();
        else if (c == 'd') {
          dab_scan(DAB_CHANNEL_5C);
          rtcm_restart();
        } else
          cdc_write(&c, 1); // echo
      }
    }

    if (si_st == SI_OK && rt.on)
      rtcm_poll();
    else if (!rt.on) {
      int dtr = cdc_dtr();
      if (dtr && !was_dtr)
        banner();
      was_dtr = dtr;
    }
    if (rt.on)
      was_dtr = cdc_dtr();
  }
}
