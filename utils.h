#ifndef __UTILS_H__
#define __UTILS_H__

#include <cstdint>

struct MOVE_INFO
{
  unsigned int pin;
  const char* cmd;
};

void wifi_init_softap(const char* ssid, void* wifi_events_handler);
bool my_setCpuFrequencyMhz(uint32_t cpu_freq_mhz);
void wdt_trigger_yield();
void set_wifi_tx_power();

#endif