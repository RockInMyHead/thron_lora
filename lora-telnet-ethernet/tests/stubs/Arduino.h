#pragma once
#include <stdint.h>
#include <stddef.h>
#include <deque>
#include <vector>
struct FakeSerial {
  std::deque<uint8_t> input;
  std::vector<uint8_t> output;
  int available(){return int(input.size());}
  int read(){uint8_t b=input.front();input.pop_front();return b;}
  size_t write(const uint8_t *b,size_t n){output.insert(output.end(),b,b+n);return n;}
};
extern FakeSerial Serial;
extern uint32_t clockMs;
inline uint32_t millis(){return clockMs;}
