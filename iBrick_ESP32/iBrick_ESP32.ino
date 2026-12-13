// iBrick ESP32: TTGO T-Display (ESP32) + ANO wheel + microSD -> Bluetooth audio
#include <SPI.h>
#include <SD.h>
#include <TFT_eSPI.h>
#include "driver/i2s.h"
#include "BluetoothA2DPSource.h"
#include "MP3DecoderHelix.h"
#include "freertos/stream_buffer.h"
using namespace libhelix;

const int SD_SCK = 25, SD_MISO = 27, SD_MOSI = 26, SD_CS = 33;
const int ENC_A = 21, ENC_B = 22;
const int BTN[5] = {13, 35, 15, 0, 2};       // center, up, left, down, right
const int I2S_BCK = 17, I2S_LRCK = 32, I2S_DIN = 12;
bool wired = false;                            // headphone jack mode
const int MAX_SONGS = 200, ROWS = 6, MAX_FOUND = 8;

SPIClass sdSPI(HSPI);
TFT_eSPI tft;
BluetoothA2DPSource a2dp;
StreamBufferHandle_t audio;

String songs[MAX_SONGS];
int count = 0, sel = 0, volume = 50;
volatile int playing = -1, request = -1;
volatile bool paused = false;
volatile int ticks = 0;

void IRAM_ATTR onWheel() {
  static const int8_t table[16] = {0,-1,1,0, 1,0,0,-1, -1,0,0,1, 0,1,-1,0};
  static uint8_t state = 0;
  state = ((state << 2) | (digitalRead(ENC_A) << 1) | digitalRead(ENC_B)) & 0x0F;
  ticks += table[state];
}

// Bluetooth devices seen while scanning
char found[MAX_FOUND][32];
volatile int foundCount = 0, chosen = -1;
int pick = 0;

bool onDevice(const char *name, esp_bd_addr_t address, int rssi) {
  if (!name || !name[0]) return false;
  for (int i = 0; i < foundCount; i++)
    if (!strncmp(found[i], name, 31)) return i == chosen;   // true = connect
  if (foundCount < MAX_FOUND) {
    strlcpy(found[foundCount], name, 32);
    foundCount++;
  }
  return false;
}

// Bluetooth asks for audio here
int32_t fillFrames(Frame *frames, int32_t n) {
  size_t want = n * sizeof(Frame);
  size_t got = paused ? 0 : xStreamBufferReceive(audio, frames, want, 0);
  memset((uint8_t *)frames + got, 0, want - got);
  return n;
}

// Jack mode: feed the DAC, applying the volume in software
void jackTask(void *) {
  static int16_t out[512];
  while (true) {
    size_t got = paused ? 0 : xStreamBufferReceive(audio, out, sizeof(out), pdMS_TO_TICKS(20));
    if (!got) { memset(out, 0, sizeof(out)); got = sizeof(out); }
    for (size_t i = 0; i < got / 2; i++) out[i] = (int32_t)out[i] * volume * volume / (127 * 127);
    size_t written;
    i2s_write(I2S_NUM_0, out, got, &written, portMAX_DELAY);
  }
}

void startJack() {
  i2s_config_t cfg = {};
  cfg.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX);
  cfg.sample_rate = 44100;
  cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  cfg.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  cfg.dma_buf_count = 8;
  cfg.dma_buf_len = 256;
  cfg.tx_desc_auto_clear = true;
  i2s_pin_config_t pins = {};
  pins.mck_io_num = I2S_PIN_NO_CHANGE;
  pins.bck_io_num = I2S_BCK;
  pins.ws_io_num = I2S_LRCK;
  pins.data_out_num = I2S_DIN;
  pins.data_in_num = I2S_PIN_NO_CHANGE;
  i2s_driver_install(I2S_NUM_0, &cfg, 0, nullptr);
  i2s_set_pin(I2S_NUM_0, &pins);
  xTaskCreatePinnedToCore(jackTask, "jack", 4096, nullptr, 3, nullptr, 1);
}

void push(const void *data, size_t bytes) {
  const uint8_t *p = (const uint8_t *)data;
  while (bytes && request < 0) {
    size_t sent = xStreamBufferSend(audio, p, bytes, pdMS_TO_TICKS(50));
    p += sent;
    bytes -= sent;
  }
}

// Decoder hands back PCM here
void onPCM(MP3FrameInfo &info, short *pcm, size_t len, void *ref) {
  if (info.nChans == 2) { push(pcm, len * sizeof(short)); return; }
  for (size_t i = 0; i < len && request < 0; i++) {
    short pair[2] = {pcm[i], pcm[i]};
    push(pair, sizeof(pair));
  }
}

MP3DecoderHelix mp3(onPCM);

void playerTask(void *) {
  static uint8_t buf[1024];
  File f;
  while (true) {
    if (request >= 0) {
      int next = request;
      request = -1;
      if (f) f.close();
      mp3.end();
      mp3.begin();
      f = SD.open("/" + songs[next]);
      playing = next;
    }
    if (f && !paused) {
      int n = f.read(buf, sizeof(buf));
      if (n > 0) mp3.write(buf, n);
      else { f.close(); request = (playing + 1) % count; }
    }
    vTaskDelay(1);
  }
}

void drawScan() {
  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.drawString(chosen < 0 ? "Pick your headphones" : "Connecting...", 4, 2, 2);
  int top = (pick / ROWS) * ROWS;
  for (int i = top; i < foundCount && i < top + ROWS; i++) {
    tft.setTextColor(i == pick ? TFT_BLACK : TFT_WHITE, i == pick ? TFT_WHITE : TFT_BLACK);
    tft.drawString(found[i], 4, 22 + (i - top) * 18, 2);
  }
}

void draw() {
  tft.fillScreen(TFT_BLACK);
  if (!wired && !a2dp.is_connected()) { drawScan(); return; }
  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.drawString(String(wired ? "JACK" : "BT") + "  vol " + volume +
                 (paused ? "  paused" : ""), 4, 2, 2);
  int top = (sel / ROWS) * ROWS;
  for (int i = top; i < count && i < top + ROWS; i++) {
    uint16_t bg = i == sel ? TFT_WHITE : TFT_BLACK;
    uint16_t fg = i == sel ? TFT_BLACK : (i == playing ? TFT_GREEN : TFT_WHITE);
    tft.setTextColor(fg, bg);
    tft.drawString(songs[i].substring(0, songs[i].length() - 4).substring(0, 30),
                   4, 22 + (i - top) * 18, 2);
  }
}

void fail(const char *msg) {
  tft.drawString(msg, 4, 50, 2);
  while (true) delay(1000);
}

void setup() {
  Serial.begin(115200);
  tft.init();
  tft.setRotation(1);
  tft.fillScreen(TFT_BLACK);

  pinMode(ENC_A, INPUT_PULLUP);
  pinMode(ENC_B, INPUT_PULLUP);
  for (int pin : BTN) pinMode(pin, INPUT_PULLUP);
  attachInterrupt(ENC_A, onWheel, CHANGE);
  attachInterrupt(ENC_B, onWheel, CHANGE);

  sdSPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
  if (!SD.begin(SD_CS, sdSPI)) fail("SD card not found");
  File root = SD.open("/");
  for (File f = root.openNextFile(); f && count < MAX_SONGS; f = root.openNextFile()) {
    String name = f.name();
    String lower = name;
    lower.toLowerCase();
    if (!f.isDirectory() && lower.endsWith(".mp3") && !name.startsWith("."))
      songs[count++] = name;
  }
  if (!count) fail("No MP3 files on card");

  audio = xStreamBufferCreate(16 * 1024, 1);
  wired = digitalRead(BTN[2]) == LOW;          // hold wheel left at power-on
  if (wired) {
    startJack();
  } else {
    a2dp.set_auto_reconnect(true);
    a2dp.set_data_callback_in_frames(fillFrames);
    a2dp.set_ssid_callback(onDevice);
    a2dp.start();                               // reconnects to the last pair, else scans
    a2dp.set_volume(volume);
  }
  xTaskCreatePinnedToCore(playerTask, "player", 8192, nullptr, 2, nullptr, 1);
  draw();
}

void loop() {
  static bool was[5] = {false};
  static bool wasConnected = false;
  static int shown = -1, listed = 0;
  static unsigned long heldSince = 0;
  bool connected = wired || a2dp.is_connected();
  bool dirty = false;

  int steps = ticks / 4;          // flip the sign if the wheel scrolls backwards
  if (steps) {
    ticks -= steps * 4;
    if (connected) sel = constrain(sel + steps, 0, count - 1);
    else pick = constrain(pick + steps, 0, max(foundCount - 1, 0));
    dirty = true;
  }

  for (int i = 0; i < 5; i++) {
    bool down = digitalRead(BTN[i]) == LOW;
    if (down && !was[i] && !connected) {
      if (i == 0 && foundCount) { chosen = pick; dirty = true; }
    } else if (down && !was[i]) {
      if (i == 0) {                                  // center: play / pause
        if (sel == playing) paused = !paused;
        else { paused = false; request = sel; }
      }
      if (i == 1) volume = min(volume + 8, 127);     // up
      if (i == 3) volume = max(volume - 8, 0);       // down
      if ((i == 2 || i == 4) && playing >= 0) {      // left / right: skip
        sel = (playing + (i == 4 ? 1 : count - 1)) % count;
        paused = false;
        request = sel;
      }
      if (!wired) a2dp.set_volume(volume);
      dirty = true;
    }
    was[i] = down;
  }

  // hold center for 3 seconds: forget the headphones and scan again
  if (wired || !was[0]) heldSince = millis();
  else if (millis() - heldSince > 3000) {
    a2dp.clean_last_connection();
    ESP.restart();
  }

  if (connected != wasConnected || playing != shown || foundCount != listed) {
    if (wasConnected && !connected) chosen = -1;
    wasConnected = connected;
    listed = foundCount;
    shown = playing;
    dirty = true;
  }
  if (dirty) draw();
  delay(20);
}
