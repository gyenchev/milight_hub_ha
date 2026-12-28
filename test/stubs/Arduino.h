// Minimal host-side Arduino shim for native unit tests.
#pragma once

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <math.h>
#include <string>

#define ARDUINOJSON_ENABLE_ARDUINO_STRING 1

typedef uint8_t byte;

#define PROGMEM
#define PSTR(x) x
#define F(x) (x)
#define sprintf_P sprintf
#define snprintf_P snprintf

#ifndef constrain
#define constrain(amt, low, high) ((amt) < (low) ? (low) : ((amt) > (high) ? (high) : (amt)))
#endif
#ifndef min
#define min(a, b) ((a) < (b) ? (a) : (b))
#endif
#ifndef max
#define max(a, b) ((a) > (b) ? (a) : (b))
#endif

class String {
public:
  String() {}
  String(const char* s) : s_(s ? s : "") {}
  String(const std::string& s) : s_(s) {}
  String(char c) : s_(1, c) {}
  String(int v) { char b[32]; snprintf(b, sizeof(b), "%d", v); s_ = b; }
  String(unsigned int v) { char b[32]; snprintf(b, sizeof(b), "%u", v); s_ = b; }
  String(long v) { char b[32]; snprintf(b, sizeof(b), "%ld", v); s_ = b; }
  String(unsigned long v) { char b[32]; snprintf(b, sizeof(b), "%lu", v); s_ = b; }

  const char* c_str() const { return s_.c_str(); }
  size_t length() const { return s_.size(); }
  bool isEmpty() const { return s_.empty(); }

  bool equalsIgnoreCase(const char* other) const { return strcasecmp(s_.c_str(), other) == 0; }
  bool equalsIgnoreCase(const String& other) const { return equalsIgnoreCase(other.c_str()); }

  unsigned char concat(const char* other) { s_ += other; return 1; }
  unsigned char concat(const String& other) { s_ += other.s_; return 1; }

  bool operator==(const char* other) const { return s_ == other; }
  bool operator==(const String& other) const { return s_ == other.s_; }

  String& operator+=(const char* other) { s_ += other; return *this; }
  String& operator+=(const String& other) { s_ += other.s_; return *this; }
  String operator+(const char* other) const { return String(s_ + other); }
  String operator+(const String& other) const { return String(s_ + other.s_); }

  std::string s_;
};

class Stream {
public:
  virtual ~Stream() {}
  virtual size_t readBytes(uint8_t* buffer, size_t length) { (void)buffer; (void)length; return 0; }
  virtual size_t write(const uint8_t* buffer, size_t length) { (void)buffer; (void)length; return 0; }
  virtual size_t write(uint8_t) { return 0; }
  virtual String readStringUntil(char) { return String(); }
  virtual long parseInt() { return 0; }
  virtual int available() { return 0; }
  virtual int read() { return -1; }
  size_t print(const char*) { return 0; }
  size_t print(char) { return 0; }
  size_t print(int) { return 0; }
  size_t print(unsigned int) { return 0; }
  size_t print(long) { return 0; }
  size_t print(unsigned long) { return 0; }
  size_t print(const String&) { return 0; }
  size_t println(const char*) { return 0; }
  size_t println(int) { return 0; }
  size_t println(unsigned int) { return 0; }
  size_t println(const String&) { return 0; }
  void printf(const char*, ...) {}
};

class HardwareSerial {
public:
  void begin(unsigned long) {}
  template <typename T> void print(const T&) {}
  template <typename T> void println(const T&) {}
  void println() {}
  void printf(const char*, ...) {}
  void printf_P(const char*, ...) {}
};

extern HardwareSerial Serial;

unsigned long millis();
