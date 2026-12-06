#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "pico/stdlib.h"
#include "pico/cyw43_arch.h"
#include "lwip/apps/http_client.h"
#include "lwip/ip4_addr.h"
#include "yukon.hpp"

/*
Obtain the current CheerLights colour from the internet and show it on an LED Strip connected to Yukon.
For more information about CheerLights, visit: https://cheerlights.com/

This example needs the credentials of your WiFi network when it is built. Set WIFI_SSID and
WIFI_PASSWORD in your environment, or pass them to CMake with -DWIFI_SSID and -DWIFI_PASSWORD.

Hold "Boot" to exit the program (can take up to 5 seconds).
*/

using namespace pimoroni;

// Constants
const Slot& STRIP_SLOT = SLOT2;
const Slot& RM2_SLOT = SLOT5;
const char* const COLOUR_NAMES[] = { "R", "G", "B" };
constexpr float CONNECTION_INTERVAL = 1.0f;             // The time to sleep between each connection check
constexpr float REQUEST_INTERVAL = 5.0f;                // The time to sleep between each internet request
constexpr uint STRIP_TYPE = LEDStripModule::NEOPIXEL;   // Change to LEDStripModule::DOTSTAR for APA102 style strips
                                                        // Two Neopixel strips can be driven too, by using LEDStripModule::DUAL_NEOPIXEL
constexpr uint STRIP_PIO = 0;                           // The PIO system to use (0 or 1) to drive the strip(s)
constexpr uint STRIP_SM = 0;                            // The State Machines (SM) to use to drive the strip(s)
constexpr uint LEDS_PER_STRIP = 60;                     // How many LEDs are on the strip
constexpr float BRIGHTNESS = 1.0f;                      // The max brightness of the LEDs (only supported by APA102s)
const char* const SERVER = "api.thingspeak.com";        // Where the current CheerLights colour is published
const char* const URI = "/channels/1417/field/2/last.json";

// Variables
Yukon yukon;                                            // Create a new Yukon object
LEDStripModule leds(STRIP_TYPE,                         // Create a LEDStripModule object, with the details of the attached strip(s)
                    STRIP_PIO,
                    STRIP_SM,
                    LEDS_PER_STRIP,
                    BRIGHTNESS);
RM2WirelessModule wireless;                             // Create a RM2WirelessModule object

// The reply to the current internet request, and whether it has finished
char reply[512];
size_t reply_length = 0;
volatile bool request_done = false;
volatile bool request_ok = false;

// Function to collect the body of the reply as it arrives
err_t receive_reply(void*, struct altcp_pcb* connection, struct pbuf* data, err_t) {
  if(data != nullptr) {
    size_t space = sizeof(reply) - 1 - reply_length;
    reply_length += pbuf_copy_partial(data, &reply[reply_length], std::min<size_t>(data->tot_len, space), 0);
    reply[reply_length] = '\0';
    altcp_recved(connection, data->tot_len);
    pbuf_free(data);
  }
  return ERR_OK;
}

// Function to note when the request has finished, and whether it succeeded
void request_finished(void*, httpc_result_t result, u32_t, u32_t status, err_t) {
  request_ok = result == HTTPC_RESULT_OK && status == 200;
  request_done = true;
}

// Function to get the current CheerLights colour from the internet, returning whether it succeeded
bool get_colour(uint8_t colour[3]) {
  static httpc_connection_t settings = {};
  settings.result_fn = request_finished;

  reply_length = 0;
  reply[0] = '\0';
  request_done = false;
  request_ok = false;

  cyw43_arch_lwip_begin();
  err_t started = httpc_get_file_dns(SERVER, HTTP_DEFAULT_PORT, URI, &settings, receive_reply, nullptr, nullptr);
  cyw43_arch_lwip_end();
  if(started != ERR_OK) {
    return false;
  }
  while(!request_done) {
    sleep_ms(10);
  }

  // Find the colour in the reply, written as "field2":"#rrggbb"
  const char* field = strstr(reply, "\"field2\":\"#");
  if(!request_ok || field == nullptr || strlen(field) < 17) {
    return false;
  }
  field += 11;
  for(uint i = 0; i < 3; i++) {
    char hex[3] = { field[i * 2], field[i * 2 + 1], '\0' };
    colour[i] = (uint8_t)strtoul(hex, nullptr, 16);
  }
  return true;
}

int main() {
  stdio_init_all();
  yukon.init();

  if(strlen(WIFI_SSID) == 0) {
    printf("No WiFi network set. Build the program with WIFI_SSID and WIFI_PASSWORD set to your WiFi credentials\n");
    while(true) {
      sleep_ms(100);
    }
  }

  yukon.register_with_slot(leds, STRIP_SLOT);          // Register the LEDStripModule object with the slot
  yukon.register_with_slot(wireless, RM2_SLOT);        // Register the RM2WirelessModule object with the slot
  YukonError error = yukon.verify_and_initialise();    // Verify that the modules are attached to Yukon, and initialise them
  bool wireless_started = error == YukonError::NONE;

  if(error == YukonError::NONE) {
    cyw43_arch_enable_sta_mode();                       // Turn on WLAN communications

    // Connect to WLAN
    printf("Connecting to network '%s'\n", WIFI_SSID);
    cyw43_arch_wifi_connect_async(WIFI_SSID, WIFI_PASSWORD, CYW43_AUTH_WPA2_AES_PSK);

    // Wait until the connection is established
    int status = cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA);
    while(status != CYW43_LINK_UP && status >= 0) {
      printf("Waiting for connection...\n");
      sleep_ms((uint32_t)(CONNECTION_INTERVAL * 1000.0f));
      status = cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA);
    }

    if(status != CYW43_LINK_UP) {
      printf("Could not connect to '%s'. Check the network name and password the program was built with\n", WIFI_SSID);
    }
    else {
      // Print out our IP address
      printf("Connected on %s\n", ip4addr_ntoa(netif_ip4_addr(&cyw43_state.netif[CYW43_ITF_STA])));

      // Turn on power to the module slots and the LED strip
      error = yukon.enable_main_output();
      if(error == YukonError::NONE) {
        leds.enable();
      }

      // Loop until the BOOT/USER button is pressed
      while(error == YukonError::NONE && !yukon.is_boot_pressed()) {

        // Get the current CheerLights colour from the internet
        uint8_t colour[3];
        if(get_colour(colour)) {

          // Print out the Cheerlights colour
          for(uint i = 0; i < 3; i++) {
            printf("%s = %u, ", COLOUR_NAMES[i], colour[i]);
          }
          printf("\n");

          // Apply the colour to all the LEDs and send them to the strip
          for(uint led = 0; led < leds.strip().num_leds; led++) {
            leds.strip().set_rgb(led, colour[0], colour[1], colour[2]);
          }
          leds.strip().update();
        }
        else {
          printf("Could not get the CheerLights colour\n");
        }

        // Monitor sensors for a number of seconds, recording the min, max, and average for each
        error = yukon.monitored_sleep(REQUEST_INTERVAL);
      }
    }
  }

  if(error != YukonError::NONE) {
    printf("%s: %s\n", error_name(error), yukon.last_error_message());
  }

  // Put the board back into a safe state, regardless of how the program may have ended
  yukon.reset();

  // Disconnect from WiFi
  if(wireless_started) {
    cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA);
  }

  // Keep running rather than return from main(), which halts the chip and its USB connection
  while(true) {
    sleep_ms(100);
  }
}
