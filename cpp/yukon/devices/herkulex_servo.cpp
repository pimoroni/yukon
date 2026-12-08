// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include <algorithm>
#include <cmath>
#include <cstring>
#include "pico/stdlib.h"
#include "herkulex_servo.hpp"
#include "../float_repr.hpp"
#include "../logging.hpp"

namespace pimoroni {

  //--------------------------------------------------
  // HerkuleXServo
  //--------------------------------------------------
  HerkuleXServo::HerkuleXServo(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, float timeout)
    : servo_id(id)
    , uart(uart)
    , duplexer(duplexer)
    , timeout(timeout) {
    if(id > BROADCAST_ID) {
      panic("id out of range. Expected 0 to %u", BROADCAST_ID);
    }

    if(timeout <= 0.0f) {
      panic("timeout out of range. Expected greater than 0");
    }
  }

  bool HerkuleXServo::init() {
    if(servo_id == BROADCAST_ID) {
      return true;
    }

    logging::info("> Searching for Serial Servo #%u ... ", servo_id);

    if(!verify_id()) {
      return false;
    }

    logging::info("found\n");

    current_mode = mode();
    led_colour = led().value_or(0);
    uint8_t offset;
    offset_raw = read(RAM_READ, RAM_CALIBRATION_DIFFERENCE, &offset, 1) ? (int8_t)offset : 0;
    return true;
  }

  bool HerkuleXServo::detect(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, float timeout) {
    if(id == BROADCAST_ID) {
      panic("cannot detect using the broadcast ID");
    }

    send(id, uart, duplexer, STAT, nullptr, 0);
    uint8_t data[MAX_DATA];
    uint size;
    bool nothing_received;
    if(receive(id, uart, timeout, STAT, data, size, nothing_received)) {
      return true;
    }

    // Check if the reply was invalid, which only a bus fault would give
    if(!nothing_received) {
      logging::warn("Serial Servo #%u gave an invalid reply\n", id);
    }
    return false;
  }

  bool HerkuleXServo::verify_id() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot verify the ID when broadcasting");
    }

    send(STAT);
    uint8_t data[MAX_DATA];
    uint size;
    bool nothing_received;
    if(receive(servo_id, uart, timeout, STAT, data, size, nothing_received)) {
      return true;
    }

    if(nothing_received) {
      logging::warn("[Servo%u] Cannot find servo\n", servo_id);
    }
    else {
      logging::warn("[Servo%u] Gave an invalid reply\n", servo_id);
    }
    return false;
  }

  bool HerkuleXServo::change_id(uint8_t new_id) {
    if(servo_id == BROADCAST_ID) {
      panic("cannot change ID when broadcasting");
    }

    if(new_id >= BROADCAST_ID) {
      panic("id out of range. Expected 0 to %u", BROADCAST_ID - 1);
    }

    logging::info("[Servo%u] Changing ID to %u ... ", servo_id, new_id);

    write_setting(RAM_ID, &new_id, 1);
    servo_id = new_id;

    if(!verify_id()) {
      return false;
    }

    logging::info("success\n");
    return true;
  }

  void HerkuleXServo::enable() {
    write(RAM_WRITE, RAM_TORQUE_CONTROL, &TORQUE_ON, 1);
  }

  void HerkuleXServo::disable() {
    write(RAM_WRITE, RAM_TORQUE_CONTROL, &TORQUE_FREE, 1);
  }

  void HerkuleXServo::brake() {
    write(RAM_WRITE, RAM_TORQUE_CONTROL, &TORQUE_BRAKE, 1);
  }

  std::optional<bool> HerkuleXServo::is_enabled() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the enabled state when broadcasting");
    }

    uint8_t received;
    if(!read(RAM_READ, RAM_TORQUE_CONTROL, &received, 1)) {
      return std::nullopt;
    }
    return received == TORQUE_ON;
  }

  std::optional<uint8_t> HerkuleXServo::mode() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the mode when broadcasting");
    }

    uint8_t received;
    if(!read(RAM_READ, RAM_CONTROL_MODE, &received, 1)) {
      return std::nullopt;
    }
    return received == 1 ? MOTOR_MODE : SERVO_MODE;
  }

  void HerkuleXServo::move_to(float angle, float duration) {
    int position = (int)((angle / DEGREES_PER_POSITION) + POSITION_CENTRE + 0.5f);
    position = std::clamp(position, 0, POSITION_MAX);

    int play_time = (int)((duration / TICK_TIME) + 0.5f);
    if(play_time < 0 || play_time > 255) {
      panic("duration out of range. Expected 0.0s to %ss", FloatRepr(255 * TICK_TIME).c_str());
    }

    jog(position, 0, play_time, SERVO_MODE);

    // The degree sign is written as its UTF-8 bytes
    logging::info("[Servo%u] Moving to %s\xc2\xb0 in %ss\n", servo_id,
                  FloatRepr((position - POSITION_CENTRE) * DEGREES_PER_POSITION).c_str(), FloatRepr(play_time * TICK_TIME).c_str());
  }

  void HerkuleXServo::drive_at(float speed) {
    int value = std::min((int)(fabsf(speed) * SPEED_MAX), SPEED_MAX);
    uint16_t jog_value = speed < 0.0f ? (value | JOG_REVERSE) : value;

    jog(jog_value, SET_TURN_MODE, 0, MOTOR_MODE);

    if(value == 0) {
      logging::info("[Servo%u] Stop driving\n", servo_id);
    }
    else {
      float driven = (float)value / SPEED_MAX;
      logging::info("[Servo%u] Driving at %s\n", servo_id, FloatRepr(speed < 0.0f ? -driven : driven).c_str());
    }
  }

  void HerkuleXServo::stop() {
    if(current_mode == MOTOR_MODE) {
      drive_at(0.0f);
    }
    else {
      jog(0, SET_STOP, 0, SERVO_MODE);
      logging::info("[Servo%u] Stop moving\n", servo_id);
    }
  }

  std::optional<uint8_t> HerkuleXServo::led() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the LED state when broadcasting");
    }

    uint8_t received;
    if(!read(RAM_READ, RAM_LED_CONTROL, &received, 1)) {
      return std::nullopt;
    }
    return received;
  }

  void HerkuleXServo::set_led(uint8_t colour) {
    led_colour = colour & (LED_GREEN | LED_BLUE | LED_RED);
    write(RAM_WRITE, RAM_LED_CONTROL, &led_colour, 1);
  }

  std::optional<float> HerkuleXServo::read_angle() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the angle when broadcasting");
    }

    uint8_t data[2];
    if(!read(RAM_READ, RAM_CALIBRATED_POSITION, data, 2)) {
      return std::nullopt;
    }
    uint16_t position = (data[0] | (data[1] << 8)) & POSITION_MASK;
    return (position - POSITION_CENTRE) * DEGREES_PER_POSITION;
  }

  std::optional<float> HerkuleXServo::read_speed() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the speed when broadcasting");
    }

    uint8_t data[2];
    if(!read(RAM_READ, RAM_DIFFERENTIAL_POSITION, data, 2)) {
      return std::nullopt;
    }
    int16_t difference = (int16_t)(data[0] | (data[1] << 8));
    return difference * DEGREES_PER_POSITION / TICK_TIME;
  }

  std::optional<float> HerkuleXServo::read_voltage() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the voltage when broadcasting");
    }

    uint8_t received;
    if(!read(RAM_READ, RAM_VOLTAGE, &received, 1)) {
      return std::nullopt;
    }
    return received * VOLTS_PER_UNIT;
  }

  std::optional<uint8_t> HerkuleXServo::read_temperature_raw() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the temperature when broadcasting");
    }

    uint8_t received;
    if(!read(RAM_READ, RAM_TEMPERATURE, &received, 1)) {
      return std::nullopt;
    }
    return received;
  }

  std::optional<uint8_t> HerkuleXServo::read_status() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the status when broadcasting");
    }

    uint8_t received;
    if(!read(RAM_READ, RAM_STATUS_ERROR, &received, 1)) {
      return std::nullopt;
    }
    return received;
  }

  void HerkuleXServo::clear_faults() {
    uint8_t cleared[] = { 0, 0 };
    write(RAM_WRITE, RAM_STATUS_ERROR, cleared, 2);
  }

  std::optional<float> HerkuleXServo::angle_offset() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the angle offset when broadcasting");
    }

    uint8_t received;
    if(!read(RAM_READ, RAM_CALIBRATION_DIFFERENCE, &received, 1)) {
      return std::nullopt;
    }
    return (int8_t)received * DEGREES_PER_POSITION;
  }

  void HerkuleXServo::try_angle_offset(float offset) {
    offset_raw = offset_to_raw(offset);
    uint8_t raw = (uint8_t)offset_raw;
    write(RAM_WRITE, RAM_CALIBRATION_DIFFERENCE, &raw, 1);
  }

  void HerkuleXServo::save_angle_offset() {
    uint8_t raw = (uint8_t)offset_raw;
    write(EEP_WRITE, RAM_CALIBRATION_DIFFERENCE + EEP_OFFSET, &raw, 1);
  }

  std::optional<HerkuleXServo::Limits> HerkuleXServo::angle_limits() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the angle limits when broadcasting");
    }

    uint8_t data[4];
    if(!read(RAM_READ, RAM_MIN_POSITION, data, 4)) {
      return std::nullopt;
    }
    float lower = ((data[0] | (data[1] << 8)) - POSITION_CENTRE) * DEGREES_PER_POSITION;
    float upper = ((data[2] | (data[3] << 8)) - POSITION_CENTRE) * DEGREES_PER_POSITION;
    return Limits{ lower, upper };
  }

  std::optional<HerkuleXServo::Limits> HerkuleXServo::voltage_limits() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the voltage limits when broadcasting");
    }

    uint8_t data[2];
    if(!read(RAM_READ, RAM_MIN_VOLTAGE, data, 2)) {
      return std::nullopt;
    }
    return Limits{ data[0] * VOLTS_PER_UNIT, data[1] * VOLTS_PER_UNIT };
  }

  void HerkuleXServo::set_angle_limits(float lower, float upper) {
    int lower_pos = (int)((lower / DEGREES_PER_POSITION) + POSITION_CENTRE + 0.5f);
    lower_pos = std::max(lower_pos, 0);
    int upper_pos = (int)((upper / DEGREES_PER_POSITION) + POSITION_CENTRE + 0.5f);
    upper_pos = std::clamp(upper_pos, 0, POSITION_MAX);
    lower_pos = std::min(lower_pos, upper_pos);

    uint8_t data[] = {
      (uint8_t)(lower_pos & 0xFF), (uint8_t)(lower_pos >> 8),
      (uint8_t)(upper_pos & 0xFF), (uint8_t)(upper_pos >> 8)
    };
    write_setting(RAM_MIN_POSITION, data, 4);
  }

  void HerkuleXServo::set_voltage_limits(float lower, float upper) {
    int lower_raw = (int)((lower / VOLTS_PER_UNIT) + 0.5f);
    lower_raw = std::max(lower_raw, 0);
    int upper_raw = (int)((upper / VOLTS_PER_UNIT) + 0.5f);
    upper_raw = std::clamp(upper_raw, 0, 254);
    lower_raw = std::min(lower_raw, upper_raw);

    uint8_t data[] = { (uint8_t)lower_raw, (uint8_t)upper_raw };
    write_setting(RAM_MIN_VOLTAGE, data, 2);
  }

  std::optional<HerkuleXServo::FaultConfig> HerkuleXServo::fault_config() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the fault configuration when broadcasting");
    }

    uint8_t data[2];
    if(!read(RAM_READ, RAM_ALARM_LED_POLICY, data, 2)) {
      return std::nullopt;
    }
    return FaultConfig{ data[0], data[1] };
  }

  void HerkuleXServo::configure_faults(uint8_t led_faults, uint8_t shutdown_faults) {
    uint8_t data[] = { (uint8_t)(led_faults & 0x7F), (uint8_t)(shutdown_faults & 0x7F) };
    write_setting(RAM_ALARM_LED_POLICY, data, 2);
  }

  void HerkuleXServo::jog(uint16_t jog_value, uint8_t flags, uint8_t play_time, uint8_t mode) {
    uint8_t set_byte = flags | (led_colour << SET_LED_SHIFT);
    uint8_t data[] = { (uint8_t)(jog_value & 0xFF), (uint8_t)(jog_value >> 8), set_byte, servo_id, play_time };

    // Check if the servo may need to change mode. It only does so from an I_JOG while its torque is off,
    // and does not then act on that I_JOG, so the I_JOG is sent again once the torque is on.
    if(servo_id == BROADCAST_ID || current_mode != mode) {
      disable();
      send(I_JOG, data, sizeof(data));
    }

    enable();
    send(I_JOG, data, sizeof(data));

    if(servo_id != BROADCAST_ID) {
      current_mode = mode;
    }
  }

  int8_t HerkuleXServo::offset_to_raw(float offset) {
    int raw = (int)((offset / DEGREES_PER_POSITION) + (offset >= 0.0f ? 0.5f : -0.5f));
    return std::clamp(raw, -128, 127);
  }

  bool HerkuleXServo::read(uint8_t command, uint8_t address, uint8_t* data, uint size) {
    uint8_t request[] = { address, (uint8_t)size };
    send(command, request, 2);

    // A reply holds the address, the length, the registers, then the two status bytes
    uint8_t reply[MAX_DATA];
    uint reply_size;
    bool nothing_received;
    if(!receive(servo_id, uart, timeout, command, reply, reply_size, nothing_received) ||
       reply_size != size + 4 || reply[0] != address || reply[1] != size) {
      return false;
    }
    memcpy(data, &reply[2], size);
    return true;
  }

  void HerkuleXServo::write(uint8_t command, uint8_t address, const uint8_t* data, uint size) {
    if(size + 2 > MAX_DATA) {
      panic("Too many bytes for one write. The most is %u", MAX_DATA - 2);
    }
    uint8_t request[MAX_DATA];
    request[0] = address;
    request[1] = size;
    memcpy(&request[2], data, size);
    send(command, request, size + 2);
  }

  void HerkuleXServo::write_setting(uint8_t address, const uint8_t* data, uint size) {
    write(EEP_WRITE, address + EEP_OFFSET, data, size);
    write(RAM_WRITE, address, data, size);
  }

  void HerkuleXServo::send(uint8_t command, const uint8_t* data, uint size) {
    send(servo_id, uart, duplexer, command, data, size);
  }

  void HerkuleXServo::checksums(uint8_t size, uint8_t id, uint8_t command, const uint8_t* data, uint data_size, uint8_t& checksum1, uint8_t& checksum2) {
    // [From the HerkuleX manual]
    // Checksum1 = (PacketSize ^ pID ^ CMD ^ Data[0] ^ ... ^ Data[n]) & 0xFE
    // Checksum2 = (~Checksum1) & 0xFE
    uint8_t value = size ^ id ^ command;
    for(uint i = 0; i < data_size; i++) {
      value ^= data[i];
    }
    checksum1 = value & 0xFE;
    checksum2 = ~checksum1 & 0xFE;
  }

  void HerkuleXServo::send(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, uint8_t command, const uint8_t* data, uint size) {
    if(size > MAX_DATA) {
      panic("Too much data for one frame. The most is %u bytes", MAX_DATA);
    }

    uint8_t frame[MAX_FRAME_SIZE];
    uint8_t frame_size = FRAME_HEADER_LENGTH + size;
    frame[0] = FRAME_HEADER;
    frame[1] = FRAME_HEADER;
    frame[2] = frame_size;
    frame[3] = id;
    frame[4] = command;
    checksums(frame_size, id, command, data, size, frame[5], frame[6]);
    if(size > 0) {
      memcpy(&frame[FRAME_HEADER_LENGTH], data, size);
    }

    // Drive the data line from TX with the RX buffer off. Replies come back on the 4-pin header's own wire.
    duplexer.send_on_data();

    // Clear out the receive FIFO of anything not in reply to this request
    while(uart_is_readable(uart)) {
      uart_getc(uart);
    }

    uart_write_blocking(uart, frame, frame_size);
  }

  bool HerkuleXServo::receive(uint8_t id, uart_inst_t* uart, float timeout, uint8_t command, uint8_t* data, uint& size, bool& nothing_received) {
    absolute_time_t end = make_timeout_time_ms((uint32_t)(1000.0f * timeout + 0.5f));

    // Gather bytes until they hold a valid reply, or the time runs out
    uint8_t buffer[MAX_FRAME_SIZE * 3];
    uint count = 0;
    nothing_received = true;
    while(!time_reached(end)) {
      uint8_t byte;
      if(!read_bus_byte(uart, byte)) {
        continue;
      }
      nothing_received = false;

      // Check if the buffer is full, which only bytes that are not a reply can cause, and drop the oldest
      if(count == sizeof(buffer)) {
        memmove(buffer, &buffer[1], --count);
      }
      buffer[count++] = byte;

      if(find_frame(buffer, count, id, command, data, size)) {
        return true;
      }
    }
    return false;
  }

  bool HerkuleXServo::find_frame(const uint8_t* buffer, uint count, uint8_t id, uint8_t command, uint8_t* data, uint& size) {
    // Try each byte as the start, so a stray byte or a bad frame does not hide a good one
    for(uint start = 0; start + FRAME_HEADER_LENGTH <= count; start++) {
      const uint8_t* frame = &buffer[start];
      if(frame[0] != FRAME_HEADER || frame[1] != FRAME_HEADER) {
        continue;
      }

      uint frame_size = frame[2];
      if(frame_size < FRAME_HEADER_LENGTH || frame_size > MAX_FRAME_SIZE || start + frame_size > count) {
        continue;
      }

      if(frame[3] != id || frame[4] != (command | REPLY_FLAG)) {
        continue;
      }

      uint data_size = frame_size - FRAME_HEADER_LENGTH;
      uint8_t checksum1, checksum2;
      checksums(frame_size, frame[3], frame[4], &frame[FRAME_HEADER_LENGTH], data_size, checksum1, checksum2);
      if(checksum1 == frame[5] && checksum2 == frame[6]) {
        memcpy(data, &frame[FRAME_HEADER_LENGTH], data_size);
        size = data_size;
        return true;
      }
    }
    return false;
  }


  //--------------------------------------------------
  // HerkuleXServoBroadcaster
  //--------------------------------------------------
  HerkuleXServoBroadcaster::HerkuleXServoBroadcaster(uart_inst_t* uart, Duplexer& duplexer, float timeout)
    : servo(HerkuleXServo::BROADCAST_ID, uart, duplexer, timeout) {
  }

  void HerkuleXServoBroadcaster::enable_all() {
    servo.enable();
  }

  void HerkuleXServoBroadcaster::disable_all() {
    servo.disable();
  }

  void HerkuleXServoBroadcaster::brake_all() {
    servo.brake();
  }

  void HerkuleXServoBroadcaster::move_all_to(float angle, float duration) {
    servo.move_to(angle, duration);
  }

  void HerkuleXServoBroadcaster::drive_all_at(float speed) {
    servo.drive_at(speed);
  }

  void HerkuleXServoBroadcaster::set_all_leds(uint8_t colour) {
    servo.set_led(colour);
  }

  void HerkuleXServoBroadcaster::clear_all_faults() {
    servo.clear_faults();
  }

  void HerkuleXServoBroadcaster::try_all_angle_offsets(float offset) {
    servo.try_angle_offset(offset);
  }

  void HerkuleXServoBroadcaster::save_all_angle_offsets() {
    servo.save_angle_offset();
  }

  void HerkuleXServoBroadcaster::set_all_angle_limits(float lower, float upper) {
    servo.set_angle_limits(lower, upper);
  }

  void HerkuleXServoBroadcaster::set_all_voltage_limits(float lower, float upper) {
    servo.set_voltage_limits(lower, upper);
  }

  void HerkuleXServoBroadcaster::configure_all_faults(uint8_t led_faults, uint8_t shutdown_faults) {
    servo.configure_faults(led_faults, shutdown_faults);
  }

}
