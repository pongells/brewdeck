// Sound on the Guition JC4880P443: an ES8311 codec (I2C 0x18, on the touch controller's bus) fed over I2S, and an
// NS4150 amplifier (enable pin, active high) into the board's 2-pin speaker socket. The notes: sound_notes.h.
// The first sound sets everything up (start-up is unchanged without one); each plays in a small task of its own, so
// the UI never waits; a new sound cuts the one playing short. The amplifier is on only while a sound plays, after the
// I2S clocks run and before they stop (that order avoids a pop).
#include <math.h>
#include "brewdeck_core.h"
#include "sound_notes.h"
#include "touch_gt911.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/i2s_std.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static const int RATE = 16000;
static const gpio_num_t PIN_PA = GPIO_NUM_11;
static const uint8_t CODEC_ADDR = 0x18;
// DAC volume register (0xBF = 0 dB, 0.5 dB a step): 100 % = 0xAC (-9.5 dB, under full scale to spare a small 8 ohm
// speaker), 3 dB less per 10 % (sound_volume_db): 80 % (the default) = 0xA0, 10 % = 0x76 (-36.5 dB)
static uint8_t dac_volume(int pct) { return (uint8_t)(0xAC + (int)lroundf(2.0f * sound_volume_db(pct))); }

static QueueHandle_t g_q;
static i2s_chan_handle_t g_tx;
static i2c_master_dev_handle_t g_codec;
static bool g_failed;
static volatile int g_volume = BD_SOUND_VOLUME_DEFAULT;   // asked for (UI task); the sound task writes it to the codec
static int g_volume_set = BD_SOUND_VOLUME_DEFAULT;        // in the codec

static bool codec_write(uint8_t reg, uint8_t val) {
  const uint8_t b[2] = {reg, val};
  return i2c_master_transmit(g_codec, b, 2, 50) == ESP_OK;
}

static bool setup(void) {
  i2c_master_bus_handle_t bus = (i2c_master_bus_handle_t)touch_i2c_bus();
  if (!bus || i2c_master_probe(bus, CODEC_ADDR, 50) != ESP_OK) { bd_log("sound: no codec at 0x18"); return false; }
  i2c_device_config_t dc = {};
  dc.dev_addr_length = I2C_ADDR_BIT_LEN_7;
  dc.device_address = CODEC_ADDR;
  dc.scl_speed_hz = 100000;
  if (i2c_master_bus_add_device(bus, &dc, &g_codec) != ESP_OK) return false;

  gpio_config_t g = {};
  g.pin_bit_mask = 1ULL << PIN_PA;
  g.mode = GPIO_MODE_OUTPUT;
  gpio_config(&g);
  gpio_set_level(PIN_PA, 0);

  // I2S master, 16 kHz 16-bit stereo, MCLK = 256 x 16 kHz on its pin: the codec runs from it
  i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
  cc.auto_clear = true;
  if (i2s_new_channel(&cc, &g_tx, NULL) != ESP_OK) return false;
  i2s_std_config_t sc = {};
  sc.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(RATE);
  sc.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;
  sc.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
  sc.gpio_cfg.mclk = GPIO_NUM_13;
  sc.gpio_cfg.bclk = GPIO_NUM_12;
  sc.gpio_cfg.ws = GPIO_NUM_10;
  sc.gpio_cfg.dout = GPIO_NUM_9;
  sc.gpio_cfg.din = I2S_GPIO_UNUSED;
  if (i2s_channel_init_std_mode(g_tx, &sc) != ESP_OK || i2s_channel_enable(g_tx) != ESP_OK) return false;

  // the codec as an I2S slave on that MCLK, its DAC to the output (the register sequence of Espressif's es8311 driver)
  static const uint8_t seq[][2] = {
      {0x44, 0x08}, {0x44, 0x08}, {0x01, 0x30}, {0x02, 0x10}, {0x02, 0x00}, {0x03, 0x10}, {0x16, 0x24}, {0x04, 0x10},
      {0x05, 0x00}, {0x0B, 0x00}, {0x0C, 0x00}, {0x10, 0x1F}, {0x11, 0x7F}, {0x00, 0x80},
      {0x01, 0x3F}, {0x02, 0x00}, {0x05, 0x00}, {0x03, 0x10}, {0x04, 0x10}, {0x07, 0x00}, {0x08, 0xFF}, {0x06, 0x03},
      {0x09, 0x0C}, {0x0A, 0x0C},
      {0x0D, 0x01}, {0x0E, 0x02}, {0x12, 0x00}, {0x13, 0x10}, {0x1C, 0x6A}, {0x37, 0x08},
      {0x32, dac_volume(BD_SOUND_VOLUME_DEFAULT)}, {0x31, 0x00}};
  for (auto &r : seq)
    if (!codec_write(r[0], r[1])) { bd_log("sound: codec did not answer"); return false; }
  return true;
}

// one note; false if another sound was asked for meanwhile (it then plays instead)
static bool tone(const sound_note &n) {
  static int16_t buf[2 * 256];
  const int total = RATE * n.ms / 1000;
  for (int i = 0; i < total; i += 256) {
    if (uxQueueMessagesWaiting(g_q)) return false;
    const int k = total - i < 256 ? total - i : 256;
    for (int j = 0; j < k; j++) buf[2 * j] = buf[2 * j + 1] = (int16_t)(32767.0f * sound_sample(n, i + j, total, RATE));
    size_t w = 0;
    i2s_channel_write(g_tx, buf, k * 4, &w, 1000);
  }
  return true;
}
static bool silence(int ms) { return tone(sound_note{0, (uint16_t)ms, 0}); }

static void play(bd_sound_kind kind) {
  const int v = g_volume;
  if (v != g_volume_set && codec_write(0x32, dac_volume(v))) g_volume_set = v;
  silence(40);                                      // clocks running before the amplifier wakes
  gpio_set_level(PIN_PA, 1);
  // 100 ms of silence through the amplifier before the first note: it needs that long to start, or it eats the
  // first note's beginning (heard as a short first beep). Written as samples, so it follows the audio clock.
  bool on = silence(100);
  for (int i = 0; on && i < SOUND_MAX_NOTES && SOUND_NOTES[kind][i].ms; i++) on = tone(SOUND_NOTES[kind][i]);
  if (on) silence(60);                           // let the last fade leave the amplifier
  gpio_set_level(PIN_PA, 0);
}

static void sound_task(void *) {
  bool ready = false;
  for (;;) {
    uint8_t kind;
    xQueueReceive(g_q, &kind, portMAX_DELAY);
    if (!ready && !g_failed) {
      ready = setup();
      g_failed = !ready;
      bd_log(ready ? "sound: codec and I2S set up" : "sound: not available (set-up failed)");
    }
    if (ready) play((bd_sound_kind)kind);
  }
}

bool bd_sound_available(void) { return !g_failed && touch_i2c_bus() != NULL; }

void bd_sound_volume(int pct) { g_volume = sound_volume_clamp(pct); }

void bd_sound(bd_sound_kind kind) {
  if (g_failed || kind < 0 || kind >= BD_SOUND_KINDS) return;
  if (!g_q) {
    g_q = xQueueCreate(1, 1);
    if (!g_q || xTaskCreate(sound_task, "sound", 4096, NULL, 3, NULL) != pdPASS) { g_failed = true; return; }
  }
  const uint8_t k = (uint8_t)kind;
  xQueueOverwrite(g_q, &k);
}
