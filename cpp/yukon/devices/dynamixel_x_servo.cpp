// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include <algorithm>
#include <cstring>
#include "pico/stdlib.h"
#include "dynamixel_x_servo.hpp"
#include "../float_repr.hpp"
#include "../logging.hpp"

namespace pimoroni {

  //--------------------------------------------------
  // Byte packing
  //--------------------------------------------------
  namespace {
    // Write a value into data, low byte first, as the servo expects
    void pack_u16(uint8_t* data, uint16_t value) {
      data[0] = value & 0xFF;
      data[1] = value >> 8;
    }

    void pack_u32(uint8_t* data, uint32_t value) {
      for(uint i = 0; i < 4; i++) {
        data[i] = (value >> (8 * i)) & 0xFF;
      }
    }

    uint32_t unpack_u32(const uint8_t* data) {
      return data[0] | (data[1] << 8) | (data[2] << 16) | ((uint32_t)data[3] << 24);
    }
  }


  //--------------------------------------------------
  // XServo
  //--------------------------------------------------
  XServo::XServo(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, float timeout)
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

  bool XServo::init() {
    if(servo_id == BROADCAST_ID) {
      return true;
    }

    logging::info("> Searching for Serial Servo #%u ... ", servo_id);

    if(!verify_id()) {
      return false;
    }

    logging::info("found\n");

    current_mode = mode();
    drive_mode = read_u8(ADDR_DRIVE_MODE);
    enabled = is_enabled();
    velocity_limit = read_u32(ADDR_VELOCITY_LIMIT);
    return true;
  }

  bool XServo::detect(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, float timeout) {
    if(id == BROADCAST_ID) {
      panic("cannot detect using the broadcast ID");
    }

    send_request(id, uart, duplexer, PING, nullptr, 0);
    Status status;
    Reply reply = receive(id, uart, duplexer, timeout, status);

    // Check if the reply was invalid, which only a bus fault would give
    if(reply == Reply::INVALID) {
      logging::warn("Serial Servo #%u gave an invalid reply\n", id);
    }
    return reply == Reply::VALID;
  }

  bool XServo::verify_id() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot verify the ID when broadcasting");
    }

    send_request(servo_id, uart, duplexer, PING, nullptr, 0);
    Status status;
    Reply reply = receive(servo_id, uart, duplexer, timeout, status);
    if(reply == Reply::NONE) {
      logging::warn("[Servo%u] Cannot find servo\n", servo_id);
    }
    else if(reply == Reply::INVALID) {
      logging::warn("[Servo%u] Gave an invalid reply\n", servo_id);
    }
    return reply == Reply::VALID;
  }

  bool XServo::change_id(uint8_t new_id) {
    if(servo_id == BROADCAST_ID) {
      panic("cannot change ID when broadcasting");
    }

    if(new_id >= BROADCAST_ID) {
      panic("id out of range. Expected 0 to %u", BROADCAST_ID - 1);
    }

    logging::info("[Servo%u] Changing ID to %u ... ", servo_id, new_id);

    if(!write_eeprom(ADDR_ID, &new_id, 1)) {
      return false;
    }
    servo_id = new_id;

    if(!verify_id()) {
      return false;
    }

    logging::info("success\n");
    return true;
  }

  std::optional<uint16_t> XServo::model_number() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the model number when broadcasting");
    }
    return read_u16(ADDR_MODEL_NUMBER);
  }

  bool XServo::enable() {
    bool written = write_u8(ADDR_TORQUE_ENABLE, 1);
    if(written && servo_id != BROADCAST_ID) {
      enabled = true;
    }
    return written;
  }

  bool XServo::disable() {
    bool written = write_u8(ADDR_TORQUE_ENABLE, 0);
    if(written && servo_id != BROADCAST_ID) {
      enabled = false;
    }
    return written;
  }

  std::optional<bool> XServo::is_enabled() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the enabled state when broadcasting");
    }

    std::optional<uint8_t> received = read_u8(ADDR_TORQUE_ENABLE);
    if(!received) {
      return std::nullopt;
    }
    return *received == 1;
  }

  std::optional<uint8_t> XServo::mode() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the mode when broadcasting");
    }

    std::optional<uint8_t> received = read_u8(ADDR_OPERATING_MODE);
    if(!received) {
      return std::nullopt;
    }
    return *received == OPERATING_VELOCITY ? MOTOR_MODE : SERVO_MODE;
  }

  bool XServo::move_to(float angle, float duration) {
    int position = angle_to_position(angle);

    int ms = (int)(1000.0f * duration + 0.5f);
    if(ms < 0 || ms > PROFILE_TIME_MAX) {
      panic("duration out of range. Expected 0.0s to %ss", FloatRepr(PROFILE_TIME_MAX / 1000.0f).c_str());
    }

    // Make the profile registers take times, rather than a velocity and acceleration
    if(servo_id == BROADCAST_ID || !drive_mode || !(*drive_mode & DRIVE_TIME_BASED_PROFILE)) {
      uint8_t new_drive_mode = drive_mode.value_or(0) | DRIVE_TIME_BASED_PROFILE;
      if(!write_eeprom(ADDR_DRIVE_MODE, &new_drive_mode, 1)) {
        return false;
      }
      if(servo_id != BROADCAST_ID) {
        drive_mode = new_drive_mode;
      }
    }

    if(!switch_mode(SERVO_MODE)) {
      return false;
    }

    // Write the profile's acceleration time (none, so the move is at one speed) and total time, if changed
    if(servo_id == BROADCAST_ID || profile_ms != ms) {
      uint8_t profile[8];
      pack_u32(&profile[0], 0);
      pack_u32(&profile[4], ms);
      if(!write(ADDR_PROFILE_ACCELERATION, profile, 8)) {
        return false;
      }
      if(servo_id != BROADCAST_ID) {
        profile_ms = ms;
      }
    }

    if(!write_u32(ADDR_GOAL_POSITION, position)) {
      return false;
    }

    // The degree sign is written as its UTF-8 bytes
    logging::info("[Servo%u] Moving to %s\xc2\xb0 in %ss\n", servo_id,
                  FloatRepr((position - POSITION_CENTRE) * DEGREES_PER_POSITION).c_str(), FloatRepr(ms / 1000.0f).c_str());
    return true;
  }

  bool XServo::drive_at(float speed) {
    if(!switch_mode(MOTOR_MODE)) {
      return false;
    }

    speed = std::clamp(speed, -1.0f, 1.0f);
    int velocity = (int)(speed * velocity_limit.value_or(0) + (speed >= 0.0f ? 0.5f : -0.5f));
    if(!write_u32(ADDR_GOAL_VELOCITY, (uint32_t)velocity)) {
      return false;
    }

    if(velocity == 0) {
      logging::info("[Servo%u] Stop driving\n", servo_id);
    }
    else {
      logging::info("[Servo%u] Driving at %s\n", servo_id, FloatRepr(speed).c_str());
    }
    return true;
  }

  bool XServo::stop() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot stop when broadcasting");
    }

    if(current_mode == MOTOR_MODE) {
      return drive_at(0.0f);
    }

    // Clear the profile time, so the servo holds at once rather than easing over the rest of the move
    uint8_t profile[8] = {};
    if(!write(ADDR_PROFILE_ACCELERATION, profile, 8)) {
      return false;
    }
    profile_ms = 0;

    // Make the goal the present position
    std::optional<uint32_t> position = read_u32(ADDR_PRESENT_POSITION);
    if(!position) {
      logging::warn("[Servo%u] Gave an invalid reply\n", servo_id);
      return false;
    }
    if(!write_u32(ADDR_GOAL_POSITION, *position)) {
      return false;
    }

    logging::info("[Servo%u] Stop moving\n", servo_id);
    return true;
  }

  std::optional<bool> XServo::is_led_on() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the LED state when broadcasting");
    }

    std::optional<uint8_t> received = read_u8(ADDR_LED);
    if(!received) {
      return std::nullopt;
    }
    return *received == 1;
  }

  bool XServo::set_led(bool value) {
    return write_u8(ADDR_LED, value ? 1 : 0);
  }

  std::optional<float> XServo::read_angle() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the angle when broadcasting");
    }

    std::optional<uint32_t> received = read_u32(ADDR_PRESENT_POSITION);
    if(!received) {
      return std::nullopt;
    }
    return ((int32_t)*received - POSITION_CENTRE) * DEGREES_PER_POSITION;
  }

  std::optional<float> XServo::read_speed() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the speed when broadcasting");
    }

    std::optional<uint32_t> received = read_u32(ADDR_PRESENT_VELOCITY);
    if(!received) {
      return std::nullopt;
    }
    return (int32_t)*received * DEGREES_PER_SECOND_PER_VELOCITY;
  }

  std::optional<int16_t> XServo::read_current() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the current when broadcasting");
    }

    std::optional<uint16_t> received = read_u16(ADDR_PRESENT_CURRENT);
    if(!received) {
      return std::nullopt;
    }
    return (int16_t)*received;
  }

  std::optional<float> XServo::read_voltage() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the voltage when broadcasting");
    }

    std::optional<uint16_t> received = read_u16(ADDR_PRESENT_INPUT_VOLTAGE);
    if(!received) {
      return std::nullopt;
    }
    return *received * VOLTS_PER_UNIT;
  }

  std::optional<uint8_t> XServo::read_temperature() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the temperature when broadcasting");
    }
    return read_u8(ADDR_PRESENT_TEMPERATURE);
  }

  std::optional<uint8_t> XServo::read_status() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the status when broadcasting");
    }
    return read_u8(ADDR_HARDWARE_ERROR_STATUS);
  }

  bool XServo::reboot() {
    if(!instruct(REBOOT, nullptr, 0)) {
      return false;
    }

    // A reboot turns the torque off and clears the profile, which the next move or drive sets again
    if(servo_id != BROADCAST_ID) {
      enabled = false;
      profile_ms.reset();
    }
    return true;
  }

  std::optional<float> XServo::angle_offset() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the angle offset when broadcasting");
    }

    std::optional<uint32_t> received = read_u32(ADDR_HOMING_OFFSET);
    if(!received) {
      return std::nullopt;
    }
    return (int32_t)*received * DEGREES_PER_POSITION;
  }

  bool XServo::set_angle_offset(float offset) {
    int32_t raw = (int32_t)((offset / DEGREES_PER_POSITION) + (offset >= 0.0f ? 0.5f : -0.5f));
    uint8_t data[4];
    pack_u32(data, (uint32_t)raw);
    return write_eeprom(ADDR_HOMING_OFFSET, data, 4);
  }

  std::optional<XServo::Limits> XServo::angle_limits() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the angle limits when broadcasting");
    }

    // The servo holds the max position, then the min
    uint8_t data[8];
    if(!read(ADDR_MAX_POSITION_LIMIT, data, 8)) {
      return std::nullopt;
    }
    float upper = ((int32_t)unpack_u32(&data[0]) - POSITION_CENTRE) * DEGREES_PER_POSITION;
    float lower = ((int32_t)unpack_u32(&data[4]) - POSITION_CENTRE) * DEGREES_PER_POSITION;
    return Limits{ lower, upper };
  }

  std::optional<XServo::Limits> XServo::voltage_limits() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the voltage limits when broadcasting");
    }

    // The servo holds the max voltage, then the min
    uint8_t data[4];
    if(!read(ADDR_MAX_VOLTAGE_LIMIT, data, 4)) {
      return std::nullopt;
    }
    float upper = (data[0] | (data[1] << 8)) * VOLTS_PER_UNIT;
    float lower = (data[2] | (data[3] << 8)) * VOLTS_PER_UNIT;
    return Limits{ lower, upper };
  }

  std::optional<uint8_t> XServo::temperature_limit() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the temperature limit when broadcasting");
    }
    return read_u8(ADDR_TEMPERATURE_LIMIT);
  }

  bool XServo::set_angle_limits(float lower, float upper) {
    int lower_pos = angle_to_position(lower);
    int upper_pos = angle_to_position(upper);
    lower_pos = std::min(lower_pos, upper_pos);

    // The servo holds the max position, then the min
    uint8_t data[8];
    pack_u32(&data[0], upper_pos);
    pack_u32(&data[4], lower_pos);
    return write_eeprom(ADDR_MAX_POSITION_LIMIT, data, 8);
  }

  bool XServo::set_voltage_limits(float lower, float upper) {
    int lower_raw = (int)((lower / VOLTS_PER_UNIT) + 0.5f);
    int upper_raw = (int)((upper / VOLTS_PER_UNIT) + 0.5f);
    lower_raw = std::min(lower_raw, upper_raw);

    // The servo holds the max voltage, then the min
    uint8_t data[4];
    pack_u16(&data[0], upper_raw);
    pack_u16(&data[2], lower_raw);
    return write_eeprom(ADDR_MAX_VOLTAGE_LIMIT, data, 4);
  }

  bool XServo::set_temperature_limit(int limit) {
    if(limit < 0 || limit > 255) {
      panic("limit out of range. Expected 0 to 255");
    }
    uint8_t data = limit;
    return write_eeprom(ADDR_TEMPERATURE_LIMIT, &data, 1);
  }

  int XServo::angle_to_position(float angle) {
    int position = (int)((angle / DEGREES_PER_POSITION) + POSITION_CENTRE + 0.5f);
    return std::clamp(position, 0, POSITION_MAX);
  }

  bool XServo::switch_mode(uint8_t mode) {
    if(servo_id == BROADCAST_ID || current_mode != mode) {
      uint8_t operating = mode == MOTOR_MODE ? OPERATING_VELOCITY : OPERATING_POSITION;
      if(!write_eeprom(ADDR_OPERATING_MODE, &operating, 1)) {
        return false;
      }
      if(servo_id != BROADCAST_ID) {
        current_mode = mode;
      }
    }

    if(servo_id == BROADCAST_ID || enabled != true) {
      return enable();
    }
    return true;
  }

  bool XServo::write_eeprom(uint16_t address, const uint8_t* data, uint size) {
    // An unknown torque state is turned off for the write, but not turned back on after it
    std::optional<bool> was_enabled = servo_id == BROADCAST_ID ? std::optional<bool>(true) : enabled;
    if(was_enabled != false && !disable()) {
      return false;
    }

    if(!write(address, data, size)) {
      return false;
    }

    if(was_enabled == true) {
      return enable();
    }
    return true;
  }

  bool XServo::write(uint16_t address, const uint8_t* data, uint size) {
    if(size + 2 > MAX_PARAMS) {
      panic("Too many bytes for one write. The most is %u", MAX_PARAMS - 2);
    }
    uint8_t params[MAX_PARAMS];
    pack_u16(params, address);
    memcpy(&params[2], data, size);
    return instruct(WRITE, params, size + 2);
  }

  bool XServo::write_u8(uint16_t address, uint8_t value) {
    return write(address, &value, 1);
  }

  bool XServo::write_u32(uint16_t address, uint32_t value) {
    uint8_t data[4];
    pack_u32(data, value);
    return write(address, data, 4);
  }

  bool XServo::read(uint16_t address, uint8_t* data, uint size) {
    uint8_t params[4];
    pack_u16(&params[0], address);
    pack_u16(&params[2], size);
    send_request(servo_id, uart, duplexer, READ, params, 4);

    // A reply with an error, other than the hardware error flag in its top bit, carries no valid data
    Status status;
    if(receive(servo_id, uart, duplexer, timeout, status) != Reply::VALID || (status.error & 0x7F) != 0 || status.size != size) {
      return false;
    }
    memcpy(data, status.data, size);
    return true;
  }

  std::optional<uint8_t> XServo::read_u8(uint16_t address) {
    uint8_t data;
    if(!read(address, &data, 1)) {
      return std::nullopt;
    }
    return data;
  }

  std::optional<uint16_t> XServo::read_u16(uint16_t address) {
    uint8_t data[2];
    if(!read(address, data, 2)) {
      return std::nullopt;
    }
    return data[0] | (data[1] << 8);
  }

  std::optional<uint32_t> XServo::read_u32(uint16_t address) {
    uint8_t data[4];
    if(!read(address, data, 4)) {
      return std::nullopt;
    }
    return unpack_u32(data);
  }

  bool XServo::instruct(uint8_t instruction, const uint8_t* params, uint num_params) {
    // Check if broadcasting, which gets no status reply
    if(servo_id == BROADCAST_ID) {
      send(servo_id, uart, duplexer, instruction, params, num_params);
      return true;
    }

    send_request(servo_id, uart, duplexer, instruction, params, num_params);
    Status status;
    return check_response(receive(servo_id, uart, duplexer, timeout, status), status);
  }

  bool XServo::check_response(Reply reply, const Status& status) {
    // An invalid status reply is not a failure, since the write was still sent, as in the Python library
    if(reply == Reply::NONE) {
      logging::warn("Serial servo #%u did not reply within the expected time\n", servo_id);
      return false;
    }

    // The top bit flags a hardware error, which read_status() reports, so only the rest is an error here
    if(reply == Reply::VALID && (status.error & 0x7F) != 0) {
      logging::warn("[Servo%u] Rejected the request with error %u\n", servo_id, status.error & 0x7F);
      return false;
    }
    return true;
  }

  uint16_t XServo::crc16(const uint8_t* data, uint size) {
    uint16_t crc = 0;
    for(uint i = 0; i < size; i++) {
      crc ^= data[i] << 8;
      for(uint bit = 0; bit < 8; bit++) {
        crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x8005) : (uint16_t)(crc << 1);
      }
    }
    return crc;
  }

  uint XServo::make_packet(uint8_t id, uint8_t instruction, const uint8_t* params, uint num_params, uint8_t* packet) {
    if(num_params > MAX_PARAMS) {
      panic("Too many parameters for one packet. The most is %u", MAX_PARAMS);
    }

    // Write the instruction and parameters after the header, stuffing them as they go
    uint size = HEADER_LENGTH;
    for(uint i = 0; i <= num_params; i++) {
      uint8_t byte = i == 0 ? instruction : params[i - 1];
      packet[size++] = byte;
      if(byte == 0xFD && size - HEADER_LENGTH >= 3 && packet[size - 3] == 0xFF && packet[size - 2] == 0xFF) {
        packet[size++] = 0xFD;
      }
    }

    // Fill in the header, ID and length of the instruction, parameters and CRC, then append the CRC
    packet[0] = 0xFF;
    packet[1] = 0xFF;
    packet[2] = 0xFD;
    packet[3] = 0x00;
    packet[4] = id;
    pack_u16(&packet[5], size - HEADER_LENGTH + 2);
    pack_u16(&packet[size], crc16(packet, size));
    return size + 2;
  }

  void XServo::send(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, uint8_t instruction, const uint8_t* params, uint num_params) {
    uint8_t packet[MAX_PACKET_SIZE];
    uint size = make_packet(id, instruction, params, num_params, packet);

    duplexer.send_on_data();    // Switch to sending data

    // Clear out the receive FIFO of anything not in reply to this request
    while(uart_is_readable(uart)) {
      uart_getc(uart);
    }

    uart_write_blocking(uart, packet, size);
  }

  void XServo::send_request(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, uint8_t instruction, const uint8_t* params, uint num_params) {
    uint8_t packet[MAX_PACKET_SIZE];
    uint size = make_packet(id, instruction, params, num_params, packet);
    duplexer.send_then_receive(uart, packet, size);
  }

  XServo::Reply XServo::receive(uint8_t expected_id, uart_inst_t* uart, Duplexer& duplexer, float timeout, Status& status) {
    absolute_time_t end = make_timeout_time_ms((uint32_t)(1000.0f * timeout + 0.5f));

    // Gather bytes until they hold a valid reply, or the time runs out
    uint8_t buffer[MAX_PACKET_SIZE * 3];
    uint count = 0;
    bool anything_received = false;
    absolute_time_t last_byte = get_absolute_time();
    Reply reply = Reply::NONE;
    while(!time_reached(end)) {
      uint8_t byte;
      if(!read_bus_byte(uart, byte)) {
        continue;
      }
      anything_received = true;

      // Check if the buffer is full, which only bytes that are not a reply can cause, and drop the oldest
      if(count == sizeof(buffer)) {
        memmove(buffer, &buffer[1], --count);
      }
      buffer[count++] = byte;
      last_byte = get_absolute_time();

      if(find_packet(buffer, count, expected_id, status)) {
        reply = Reply::VALID;
        break;
      }
    }

    if(anything_received) {
      busy_wait_until(delayed_by_us(last_byte, REPLY_QUIET_US));
      if(reply != Reply::VALID) {
        reply = Reply::INVALID;
      }
    }
    duplexer.send_on_data();    // Switch back to send mode
    return reply;
  }

  bool XServo::find_packet(const uint8_t* buffer, uint count, uint8_t expected_id, Status& status) {
    // Try each place a header could start, so a stray byte or a bad packet does not hide a good one
    for(uint start = 0; start + HEADER_LENGTH <= count; start++) {
      const uint8_t* packet = &buffer[start];
      if(packet[0] != 0xFF || packet[1] != 0xFF || packet[2] != 0xFD || packet[3] != 0x00) {
        continue;
      }

      // Check if the reply arrived whole, its CRC matches, and it is a status from the right servo
      uint length = packet[5] | (packet[6] << 8);
      uint end = HEADER_LENGTH + length;
      if(length < 4 || start + end > count || packet[4] != expected_id || packet[HEADER_LENGTH] != STATUS) {
        continue;
      }
      uint16_t crc = packet[end - 2] | (packet[end - 1] << 8);
      if(crc != crc16(packet, end - 2)) {
        continue;
      }

      // Copy out the error and data, removing the 0xFD that follows every 0xFF 0xFF 0xFD
      uint8_t body[MAX_PACKET_SIZE];
      uint body_size = 0;
      bool skip = false;
      for(uint i = HEADER_LENGTH + 1; i < end - 2 && body_size < sizeof(body); i++) {
        if(skip) {
          skip = false;
          continue;
        }
        body[body_size++] = packet[i];
        if(packet[i] == 0xFD && body_size >= 3 && body[body_size - 3] == 0xFF && body[body_size - 2] == 0xFF) {
          skip = true;
        }
      }
      if(body_size < 1 || body_size - 1 > MAX_DATA) {
        continue;
      }

      status.error = body[0];
      status.size = body_size - 1;
      memcpy(status.data, &body[1], status.size);
      return true;
    }
    return false;
  }


  //--------------------------------------------------
  // XServoBroadcaster
  //--------------------------------------------------
  XServoBroadcaster::XServoBroadcaster(uart_inst_t* uart, Duplexer& duplexer, float timeout)
    : servo(XServo::BROADCAST_ID, uart, duplexer, timeout) {
  }

  void XServoBroadcaster::enable_all() {
    servo.enable();
  }

  void XServoBroadcaster::disable_all() {
    servo.disable();
  }

  void XServoBroadcaster::move_all_to(float angle, float duration) {
    servo.move_to(angle, duration);
  }

  void XServoBroadcaster::set_all_leds(bool value) {
    servo.set_led(value);
  }

}
