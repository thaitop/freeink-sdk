#pragma once

// Shared by AudioManager and Microphone. Only include in Metalio audio paths.
// Lifecycle calls belong to one hardware/control task. One reader and one
// writer may stream concurrently; end/powerDown must not race their own I/O.
#include <BoardConfig.h>
#include <HardwareSerial.h>
#include <detail/MetalioPcm.h>
#include <driver/i2s_std.h>

#include <cstring>

namespace freeink { namespace metalio {
constexpr uint32_t AUDIO_RATE = 16000;

// The E-Ink4 (S3) and the Plus (S31) carry the same module on different pins and
// expanders. One MCU family per build, so the board is chosen at compile time.
#if FREEINK_DEVICE_METALIO_EINK4_PLUS
inline bool moduleBooted() { return metalioplus::ensureBooted(); }
inline bool moduleAmplifier(bool on) { return metalioplus::setAmplifier(on); }
constexpr int MODULE_UART_PORT = metalioplus::AUDIO_UART_PORT;
constexpr int MODULE_UART_RX = metalioplus::AUDIO_UART_RX;
constexpr int MODULE_UART_TX = metalioplus::AUDIO_UART_TX;
#else
inline bool moduleBooted() { return ensureBooted(); }
inline bool moduleAmplifier(bool on) { return setAmplifier(on); }
constexpr int MODULE_UART_PORT = AUDIO_UART_PORT;
constexpr int MODULE_UART_RX = AUDIO_UART_RX;
constexpr int MODULE_UART_TX = AUDIO_UART_TX;
#endif

struct AudioBus {
  i2s_chan_handle_t tx = nullptr;
  i2s_chan_handle_t rx = nullptr;
  const void* speaker = nullptr;
  const void* microphone = nullptr;
  bool txEnabled = false;
  bool rxEnabled = false;
  HardwareSerial uart{MODULE_UART_PORT};
};

inline AudioBus& audioBus() {
  static AudioBus bus;
  return bus;
}

inline void destroyAudioBus() {
  auto& b = audioBus();
  if (b.txEnabled) i2s_channel_disable(b.tx);
  if (b.rxEnabled) i2s_channel_disable(b.rx);
  b.txEnabled = b.rxEnabled = false;
  if (b.tx) i2s_del_channel(b.tx);
  if (b.rx) i2s_del_channel(b.rx);
  b.tx = b.rx = nullptr;
  b.uart.end();
}

// The module starts its I2S clocks only after it answers "SET MODE 1" (vendor
// bluetooth_audio.cc waits up to 1 s); writing before that times out.
inline bool waitModeAck(HardwareSerial& uart) {
  constexpr unsigned long ACK_TIMEOUT_MS = 1000;
  char line[48];
  size_t len = 0;
  const unsigned long start = millis();
  while (millis() - start < ACK_TIMEOUT_MS) {
    while (uart.available() > 0) {
      const int c = uart.read();
      if (c != '\r' && c != '\n') {
        if (len < sizeof(line) - 1) line[len++] = static_cast<char>(c);
        continue;
      }
      line[len] = '\0';
      len = 0;
      if (strstr(line, "ERROR") || strstr(line, "FAIL")) return false;
      if (strstr(line, "SET MODE 1")) return true;
    }
    delay(10);
  }
  return false;
}

inline bool acquireAudio(const void* owner, bool input) {
  auto& b = audioBus();
  const void*& slot = input ? b.microphone : b.speaker;
  if (slot) return slot == owner;
  if (!b.tx) {
    if (!moduleBooted() || !moduleAmplifier(false)) return false;
    // Vendor InitializeBTAudio/BtDefaultModeTask: mode 1 makes the module supply the clocks.
    b.uart.begin(115200, SERIAL_8N1, MODULE_UART_RX, MODULE_UART_TX);
    if (b.uart.print("AT+RX=2\r\n") != 9) { b.uart.end(); return false; }
    b.uart.flush();
    delay(700);
    if (b.uart.print("AT+MODE=1\r\n") != 11 || !waitModeAck(b.uart)) {
      b.uart.end();
      return false;
    }

    i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_SLAVE);
    chan.auto_clear = true;
    if (i2s_new_channel(&chan, &b.tx, &b.rx) != ESP_OK) {
      destroyAudioBus();
      return false;
    }
    i2s_std_config_t cfg = {};
    cfg.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(AUDIO_RATE);
    cfg.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO);
    cfg.gpio_cfg.mclk = I2S_GPIO_UNUSED;
    cfg.gpio_cfg.bclk = static_cast<gpio_num_t>(BoardConfig::ACTIVE.audio.bclk);
    cfg.gpio_cfg.ws = static_cast<gpio_num_t>(BoardConfig::ACTIVE.audio.lrclk);
    cfg.gpio_cfg.dout = static_cast<gpio_num_t>(BoardConfig::ACTIVE.audio.dout);
    cfg.gpio_cfg.din = static_cast<gpio_num_t>(BoardConfig::ACTIVE.mic.data);
    if (i2s_channel_init_std_mode(b.tx, &cfg) != ESP_OK ||
        i2s_channel_init_std_mode(b.rx, &cfg) != ESP_OK) {
      destroyAudioBus();
      return false;
    }
  }
  slot = owner;
  return true;
}

inline bool startAudio(const void* owner, bool input) {
  auto& b = audioBus();
  if ((input ? b.microphone : b.speaker) != owner) return false;
  bool& enabled = input ? b.rxEnabled : b.txEnabled;
  if (enabled) return true;
  if (i2s_channel_enable(input ? b.rx : b.tx) != ESP_OK) return false;
  enabled = true;
  return true;
}

inline void stopAudio(const void* owner, bool input) {
  auto& b = audioBus();
  if ((input ? b.microphone : b.speaker) != owner) return;
  bool& enabled = input ? b.rxEnabled : b.txEnabled;
  if (enabled) i2s_channel_disable(input ? b.rx : b.tx);
  enabled = false;
}

inline void releaseAudio(const void* owner, bool input) {
  auto& b = audioBus();
  const void*& slot = input ? b.microphone : b.speaker;
  if (slot != owner) return;
  stopAudio(owner, input);
  slot = nullptr;
  if (!b.speaker && !b.microphone) destroyAudioBus();
}
} }  // namespace freeink::metalio
