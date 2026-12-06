#include <cstdio>
#include <cstring>
#include "pico/stdlib.h"
#include "pico/cyw43_arch.h"
#include "yukon.hpp"

/*
Periodically scan for available WiFi networks using a RM2 Wireless Module connected to Slot 5,
and print out their details.

Hold "Boot" to exit the program (can take up to 5 seconds).
*/

using namespace pimoroni;

// Constants
const Slot& SLOT = SLOT5;
constexpr float SCAN_INTERVAL = 5.0f;   // The time to sleep between each network scan
constexpr uint MAX_NETWORKS = 32;       // The most networks to list from each scan

// Variables
Yukon yukon;                            // Create a new Yukon object
RM2WirelessModule module;               // Create a RM2WirelessModule object
cyw43_ev_scan_result_t networks[MAX_NETWORKS];  // The networks found by the current scan
uint network_count = 0;

// Function to record each network a scan finds, once each, as a network can be reported more than once
int record_network(void*, const cyw43_ev_scan_result_t* result) {
  if(result == nullptr) {
    return 0;
  }
  for(uint i = 0; i < network_count; i++) {
    if(memcmp(networks[i].bssid, result->bssid, sizeof(result->bssid)) == 0) {
      return 0;
    }
  }
  if(network_count < MAX_NETWORKS) {
    networks[network_count++] = *result;
  }
  return 0;
}

int main() {
  stdio_init_all();
  yukon.init();

  yukon.register_with_slot(module, SLOT);              // Register the RM2WirelessModule object with the slot
  YukonError error = yukon.verify_and_initialise();    // Verify that a RM2WirelessModule is attached to Yukon, and initialise it

  if(error == YukonError::NONE) {
    cyw43_arch_enable_sta_mode();                       // Turn on WLAN communications

    while(!yukon.is_boot_pressed()) {

      // Scan for nearby networks and wait for the scan to finish
      network_count = 0;
      cyw43_wifi_scan_options_t options = {};
      if(cyw43_wifi_scan(&cyw43_state, &options, nullptr, record_network) == 0) {
        while(cyw43_wifi_scan_active(&cyw43_state)) {
          sleep_ms(10);
        }
      }

      // Print out each network's ssid, bssid, channel, RSSI, security, and whether it is hidden
      for(uint i = 0; i < network_count; i++) {
        const cyw43_ev_scan_result_t& w = networks[i];
        printf("%u %.*s %02x%02x%02x%02x%02x%02x %u %d %u %d\n", i, w.ssid_len, w.ssid,
               w.bssid[0], w.bssid[1], w.bssid[2], w.bssid[3], w.bssid[4], w.bssid[5],
               w.channel, w.rssi, w.auth_mode, w.ssid_len == 0);
      }
      printf("\n");

      sleep_ms((uint32_t)(SCAN_INTERVAL * 1000.0f));
    }

    // Disconnect from WiFi
    cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA);
  }

  if(error != YukonError::NONE) {
    printf("%s: %s\n", error_name(error), yukon.last_error_message());
  }

  // Put the board back into a safe state, regardless of how the program may have ended
  yukon.reset();

  // Keep running rather than return from main(), which halts the chip and its USB connection
  while(true) {
    sleep_ms(100);
  }
}
