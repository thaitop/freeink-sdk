#pragma once
#include <cstddef>
#include <cstring>
#include <string>
#define SERIAL_8N1 0
inline std::string uartCommands;
inline int uartBegins = 0, uartEnds = 0;
inline bool uartFail = false;
inline int uartPort = -1, uartRx = -1, uartTx = -1, uartBaud = 0;
// The module's answer to AT+MODE=1 (vendor bluetooth_audio.cc waits for it).
inline std::string uartModeReply = "OK\r\nSET MODE 1\r\n";
inline std::string uartRxBuffer;
class HardwareSerial {
 public:
  explicit HardwareSerial(int n) { uartPort = n; }
  void begin(int baud, int, int rx, int tx) {
    uartBaud = baud;
    uartRx = rx;
    uartTx = tx;
    ++uartBegins;
  }
  size_t print(const char* text) {
    uartCommands += text;
    if (uartFail) return 0;
    if (strcmp(text, "AT+MODE=1\r\n") == 0) uartRxBuffer += uartModeReply;
    return strlen(text);
  }
  int available() { return static_cast<int>(uartRxBuffer.size()); }
  int read() {
    if (uartRxBuffer.empty()) return -1;
    const int c = static_cast<unsigned char>(uartRxBuffer[0]);
    uartRxBuffer.erase(0, 1);
    return c;
  }
  void flush() {}
  void end() {
    uartRxBuffer.clear();
    ++uartEnds;
  }
};
