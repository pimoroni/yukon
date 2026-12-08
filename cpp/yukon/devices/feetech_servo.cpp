// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include <algorithm>
#include <cstring>
#include "pico/stdlib.h"
#include "feetech_servo.hpp"
#include "../float_repr.hpp"
#include "../logging.hpp"

namespace pimoroni {

  //--------------------------------------------------
  // STSServo
  //--------------------------------------------------
  const STSServo::Series STSServo::STS_SERIES = { false, ADDR_STS_LOCK, 2048, 4095, 360.0f / 4096.0f };

  STSServo::STSServo(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, float timeout)
    : STSServo(id, uart, duplexer, timeout, STS_SERIES) {
  }

  STSServo::STSServo(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, float timeout, const Series& series)
    : series(series)
    , servo_id(id)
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

  bool STSServo::init() {
    if(servo_id == BROADCAST_ID) {
      return true;
    }

    logging::info("> Searching for Serial Servo #%u ... ", servo_id);

    if(!verify_id()) {
      return false;
    }

    logging::info("found\n");

    current_mode = mode();
    enabled = is_enabled();
    return true;
  }

  bool STSServo::detect(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, float timeout) {
    if(id == BROADCAST_ID) {
      panic("cannot detect using the broadcast ID");
    }

    bool any_reply = false;
    for(uint attempt = 0; attempt < ATTEMPTS; attempt++) {
      send_request(id, uart, duplexer, PING, nullptr, 0);
      Status status;
      Reply reply = receive(id, 2, uart, duplexer, timeout, status);
      if(reply == Reply::VALID) {
        return true;
      }
      any_reply |= (reply == Reply::INVALID);
    }

    // Check if replies came but none was valid, which a late switch to receive alone rarely gives
    if(any_reply) {
      logging::warn("Serial Servo #%u gave an invalid reply\n", id);
    }
    return false;
  }

  bool STSServo::verify_id() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot verify the ID when broadcasting");
    }

    bool any_reply = false;
    for(uint attempt = 0; attempt < ATTEMPTS; attempt++) {
      Status status;
      Reply reply = request(PING, nullptr, 0, 0, status);
      if(reply == Reply::VALID) {
        return true;
      }
      any_reply |= (reply == Reply::INVALID);
    }

    if(any_reply) {
      logging::warn("[Servo%u] Gave an invalid reply\n", servo_id);
    }
    else {
      logging::warn("[Servo%u] Cannot find servo\n", servo_id);
    }
    return false;
  }

  bool STSServo::change_id(uint8_t new_id) {
    if(servo_id == BROADCAST_ID) {
      panic("cannot change ID when broadcasting");
    }

    if(new_id >= BROADCAST_ID) {
      panic("id out of range. Expected 0 to %u", BROADCAST_ID - 1);
    }

    logging::info("[Servo%u] Changing ID to %u ... ", servo_id, new_id);

    // The servo answers the ID write, and the lock after it, at its new ID
    uint8_t unlocked = 0;
    if(!write(series.addr_lock, &unlocked, 1)) {
      return false;
    }
    uint8_t params[] = { ADDR_ID, new_id };
    send_request(servo_id, uart, duplexer, WRITE, params, 2);
    servo_id = new_id;
    Status status;
    Reply reply = receive(servo_id, 2, uart, duplexer, timeout, status);
    if(reply == Reply::NONE) {
      logging::warn("Serial servo #%u did not reply within the expected time\n", servo_id);
      return false;
    }
    if(reply == Reply::VALID && status.error != 0) {
      logging::warn("[Servo%u] Reported error 0x%02x on a write\n", servo_id, status.error);
      return false;
    }
    uint8_t locked = 1;
    if(!write(series.addr_lock, &locked, 1)) {
      return false;
    }

    if(!verify_id()) {
      return false;
    }

    logging::info("success\n");
    return true;
  }

  std::optional<uint16_t> STSServo::model_number() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the model number when broadcasting");
    }
    return read_u16(ADDR_MODEL_NUMBER);
  }

  bool STSServo::enable() {
    uint8_t on = 1;
    bool written = write(ADDR_TORQUE_ENABLE, &on, 1);
    if(written && servo_id != BROADCAST_ID) {
      enabled = true;
    }
    return written;
  }

  bool STSServo::disable() {
    uint8_t off = 0;
    bool written = write(ADDR_TORQUE_ENABLE, &off, 1);
    if(written && servo_id != BROADCAST_ID) {
      enabled = false;
    }
    return written;
  }

  std::optional<bool> STSServo::is_enabled() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the enabled state when broadcasting");
    }

    std::optional<uint8_t> received = read_u8(ADDR_TORQUE_ENABLE);
    if(!received) {
      return std::nullopt;
    }
    return *received == 1;
  }

  std::optional<uint8_t> STSServo::mode() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the mode when broadcasting");
    }

    std::optional<uint8_t> received = read_u8(ADDR_STS_MODE);
    if(!received) {
      return std::nullopt;
    }
    return *received == STS_MODE_WHEEL ? MOTOR_MODE : SERVO_MODE;
  }

  bool STSServo::move_to(float angle, float duration) {
    if(servo_id == BROADCAST_ID) {
      panic("cannot move to an angle over a duration when broadcasting, as each servo's start is needed");
    }

    if(duration < 0.0f) {
      panic("duration out of range. Expected 0.0s or more");
    }

    int position = angle_to_position(angle);
    if(!switch_mode(SERVO_MODE)) {
      return false;
    }

    // Calculate the speed that covers the distance in the duration. A speed of 0 is the servo's top speed.
    int speed = 0;
    if(duration > 0.0f) {
      std::optional<uint16_t> start = read_u16(ADDR_PRESENT_POSITION);
      if(!start) {
        logging::warn("[Servo%u] Gave an invalid reply\n", servo_id);
        return false;
      }
      int distance = abs(position - from_sign_magnitude(*start, SIGN_BIT));
      speed = std::clamp((int)(distance / duration + 0.5f), 1, SPEED_MAX);
    }

    // Write the acceleration (none, so the move is at one speed), goal position, goal time and goal speed,
    // then turn the torque on, so the servo heads for this goal and not the one it last had
    uint8_t goal[7] = {};
    put_u16(&goal[1], position);
    put_u16(&goal[5], speed);
    if(!write(ADDR_STS_ACCELERATION, goal, sizeof(goal)) || !enable_if_disabled()) {
      return false;
    }

    // The degree sign is written as its UTF-8 bytes
    logging::info("[Servo%u] Moving to %s\xc2\xb0 in %ss\n", servo_id,
                  FloatRepr(position_to_angle(position)).c_str(), FloatRepr(duration).c_str());
    return true;
  }

  bool STSServo::drive_at(float speed) {
    speed = std::clamp(speed, -1.0f, 1.0f);
    int value = (int)(speed * SPEED_MAX + (speed >= 0.0f ? 0.5f : -0.5f));

    if(!switch_mode(MOTOR_MODE)) {
      return false;
    }

    // Write the speed, then turn the torque on, so the servo drives at this speed and not one a move left
    if(!write_drive(DRIVE_ACCELERATION, value) || !enable_if_disabled()) {
      return false;
    }

    if(value == 0) {
      logging::info("[Servo%u] Stop driving\n", servo_id);
    }
    else {
      logging::info("[Servo%u] Driving at %s\n", servo_id, FloatRepr(speed).c_str());
    }
    return true;
  }

  bool STSServo::stop() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot stop when broadcasting");
    }

    if(current_mode == MOTOR_MODE) {
      // With no ramp, so it stops at once
      if(!write_drive(0, 0)) {
        return false;
      }
      logging::info("[Servo%u] Stop driving\n", servo_id);
      return true;
    }

    // Make the goal the present position, at top speed
    std::optional<uint16_t> position = read_u16(ADDR_PRESENT_POSITION);
    if(!position) {
      logging::warn("[Servo%u] Gave an invalid reply\n", servo_id);
      return false;
    }
    if(!write_goal(from_sign_magnitude(*position, SIGN_BIT))) {
      return false;
    }
    logging::info("[Servo%u] Stop moving\n", servo_id);
    return true;
  }

  std::optional<bool> STSServo::is_moving() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read whether moving when broadcasting");
    }

    std::optional<uint8_t> received = read_u8(ADDR_MOVING);
    if(!received) {
      return std::nullopt;
    }
    return *received != 0;
  }

  std::optional<float> STSServo::read_angle() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the angle when broadcasting");
    }

    std::optional<uint16_t> received = read_u16(ADDR_PRESENT_POSITION);
    if(!received) {
      return std::nullopt;
    }
    return position_to_angle(from_sign_magnitude(*received, SIGN_BIT));
  }

  std::optional<float> STSServo::read_speed() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the speed when broadcasting");
    }

    std::optional<uint16_t> received = read_u16(ADDR_PRESENT_POSITION + 2);
    if(!received) {
      return std::nullopt;
    }
    return from_sign_magnitude(*received, SIGN_BIT) * series.degrees_per_position;
  }

  std::optional<float> STSServo::read_load() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the load when broadcasting");
    }

    std::optional<uint16_t> received = read_u16(ADDR_PRESENT_POSITION + 4);
    if(!received) {
      return std::nullopt;
    }
    return from_sign_magnitude(*received, LOAD_SIGN_BIT) / 1000.0f;
  }

  std::optional<int> STSServo::read_current_raw() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the current when broadcasting");
    }

    std::optional<uint16_t> received = read_u16(ADDR_PRESENT_CURRENT);
    if(!received) {
      return std::nullopt;
    }
    return from_sign_magnitude(*received, SIGN_BIT);
  }

  std::optional<float> STSServo::read_voltage() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the voltage when broadcasting");
    }

    std::optional<uint8_t> received = read_u8(ADDR_PRESENT_POSITION + 6);
    if(!received) {
      return std::nullopt;
    }
    return *received * VOLTS_PER_UNIT;
  }

  std::optional<uint8_t> STSServo::read_temperature() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the temperature when broadcasting");
    }
    return read_u8(ADDR_PRESENT_POSITION + 7);
  }

  std::optional<uint8_t> STSServo::read_status() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the status when broadcasting");
    }
    return read_u8(ADDR_STATUS);
  }

  std::optional<float> STSServo::angle_offset() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the angle offset when broadcasting");
    }

    std::optional<uint16_t> received = read_u16(ADDR_STS_OFFSET);
    if(!received) {
      return std::nullopt;
    }
    return from_sign_magnitude(*received, OFFSET_SIGN_BIT) * series.degrees_per_position;
  }

  bool STSServo::set_angle_offset(float offset) {
    int raw = (int)((offset / series.degrees_per_position) + (offset >= 0.0f ? 0.5f : -0.5f));
    raw = std::clamp(raw, -(OFFSET_SIGN_BIT - 1), OFFSET_SIGN_BIT - 1);
    uint8_t data[2];
    put_u16(data, to_sign_magnitude(raw, OFFSET_SIGN_BIT));
    return write_eeprom(ADDR_STS_OFFSET, data, 2);
  }

  std::optional<STSServo::Limits> STSServo::angle_limits() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the angle limits when broadcasting");
    }

    uint8_t data[4];
    if(!read(ADDR_MIN_ANGLE_LIMIT, data, 4)) {
      return std::nullopt;
    }
    return Limits{ position_to_angle(get_u16(&data[0])), position_to_angle(get_u16(&data[2])) };
  }

  std::optional<STSServo::Limits> STSServo::voltage_limits() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the voltage limits when broadcasting");
    }

    // The servo holds the max voltage, then the min
    uint8_t data[2];
    if(!read(ADDR_MAX_VOLTAGE, data, 2)) {
      return std::nullopt;
    }
    return Limits{ data[1] * VOLTS_PER_UNIT, data[0] * VOLTS_PER_UNIT };
  }

  std::optional<uint8_t> STSServo::temperature_limit() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the temperature limit when broadcasting");
    }
    return read_u8(ADDR_MAX_TEMPERATURE);
  }

  bool STSServo::set_angle_limits(float lower, float upper) {
    int lower_pos = angle_to_position(lower);
    int upper_pos = angle_to_position(upper);
    lower_pos = std::min(lower_pos, upper_pos);

    uint8_t data[4];
    put_u16(&data[0], lower_pos);
    put_u16(&data[2], upper_pos);
    return write_eeprom(ADDR_MIN_ANGLE_LIMIT, data, 4);
  }

  bool STSServo::set_voltage_limits(float lower, float upper) {
    int lower_raw = (int)((lower / VOLTS_PER_UNIT) + 0.5f);
    int upper_raw = (int)((upper / VOLTS_PER_UNIT) + 0.5f);
    lower_raw = std::min(lower_raw, upper_raw);
    if(lower_raw < 0 || upper_raw > 255) {
      panic("voltage limits out of range. Expected 0.0V to 25.5V");
    }

    // The servo holds the max voltage, then the min
    uint8_t data[] = { (uint8_t)upper_raw, (uint8_t)lower_raw };
    return write_eeprom(ADDR_MAX_VOLTAGE, data, 2);
  }

  bool STSServo::set_temperature_limit(int limit) {
    if(limit < 0 || limit > 255) {
      panic("limit out of range. Expected 0 to 255");
    }
    uint8_t data = limit;
    return write_eeprom(ADDR_MAX_TEMPERATURE, &data, 1);
  }

  int STSServo::angle_to_position(float angle) const {
    int position = (int)((angle / series.degrees_per_position) + series.position_centre + 0.5f);
    return std::clamp(position, 0, series.position_max);
  }

  float STSServo::position_to_angle(int position) const {
    return (position - series.position_centre) * series.degrees_per_position;
  }

  uint16_t STSServo::get_u16(const uint8_t* bytes) const {
    return series.big_endian ? (bytes[0] << 8) | bytes[1] : bytes[0] | (bytes[1] << 8);
  }

  void STSServo::put_u16(uint8_t* bytes, uint16_t value) const {
    bytes[series.big_endian ? 1 : 0] = value & 0xFF;
    bytes[series.big_endian ? 0 : 1] = value >> 8;
  }

  uint16_t STSServo::to_sign_magnitude(int value, uint16_t sign_bit) {
    // Encode value as a magnitude with sign_bit set when negative, as the servo stores it
    return value < 0 ? (uint16_t)(-value) | sign_bit : (uint16_t)value;
  }

  int STSServo::from_sign_magnitude(uint16_t raw, uint16_t sign_bit) {
    return (raw & sign_bit) ? -(int)(raw & ~sign_bit) : (int)raw;
  }

  bool STSServo::write_goal(int position) {
    uint8_t goal[7] = {};
    put_u16(&goal[1], position);
    return write(ADDR_STS_ACCELERATION, goal, sizeof(goal));
  }

  bool STSServo::write_drive(uint8_t acceleration, int value) {
    uint8_t data[2];
    put_u16(data, to_sign_magnitude(value, SIGN_BIT));
    return write(ADDR_STS_ACCELERATION, &acceleration, 1) && write(ADDR_GOAL_SPEED, data, 2);
  }

  bool STSServo::switch_mode(uint8_t mode) {
    if(servo_id == BROADCAST_ID || current_mode != mode) {
      uint8_t servo_mode = mode == MOTOR_MODE ? STS_MODE_WHEEL : STS_MODE_POSITION;
      if(!disable() || !write_eeprom(ADDR_STS_MODE, &servo_mode, 1)) {
        return false;
      }
      if(servo_id != BROADCAST_ID) {
        current_mode = mode;
      }
    }
    return true;
  }

  bool STSServo::enable_if_disabled() {
    if(servo_id == BROADCAST_ID || enabled != true) {
      return enable();
    }
    return true;
  }

  bool STSServo::write_eeprom(uint8_t address, const uint8_t* data, uint size) {
    uint8_t unlocked = 0;
    uint8_t locked = 1;
    if(!write(series.addr_lock, &unlocked, 1) || !write(address, data, size)) {
      return false;
    }
    if(servo_id == BROADCAST_ID) {
      sleep_ms(EEPROM_SAVE_MS);   // A broadcast gets no reply, so wait out the save before locking
    }
    return write(series.addr_lock, &locked, 1);
  }

  bool STSServo::write(uint8_t address, const uint8_t* data, uint size) {
    uint8_t params[MAX_REQUEST_PARAMS];
    if(size + 1 > MAX_REQUEST_PARAMS) {
      panic("Too many bytes for one write. The most is %u", MAX_REQUEST_PARAMS - 1);
    }
    params[0] = address;
    memcpy(&params[1], data, size);

    if(servo_id == BROADCAST_ID) {
      send_packet(servo_id, uart, duplexer, WRITE, params, size + 1);
      return true;
    }

    // An invalid status reply is not a failure, since the write was still sent, as in the Python library
    Status status;
    Reply reply = request(WRITE, params, size + 1, 0, status);
    if(reply == Reply::NONE) {
      logging::warn("Serial servo #%u did not reply within the expected time\n", servo_id);
      return false;
    }
    if(reply == Reply::VALID && status.error != 0) {
      logging::warn("[Servo%u] Reported error 0x%02x on a write\n", servo_id, status.error);
      return false;
    }
    return true;
  }

  bool STSServo::read(uint8_t address, uint8_t* data, uint size) {
    uint8_t params[] = { address, (uint8_t)size };
    for(uint attempt = 0; attempt < ATTEMPTS; attempt++) {
      Status status;
      if(request(READ, params, 2, size, status) == Reply::VALID && status.num_params == size) {
        memcpy(data, status.params, size);
        return true;
      }
    }
    return false;
  }

  std::optional<uint16_t> STSServo::read_u16(uint8_t address) {
    uint8_t data[2];
    if(!read(address, data, 2)) {
      return std::nullopt;
    }
    return get_u16(data);
  }

  std::optional<uint8_t> STSServo::read_u8(uint8_t address) {
    uint8_t data;
    if(!read(address, &data, 1)) {
      return std::nullopt;
    }
    return data;
  }

  STSServo::Reply STSServo::request(uint8_t instruction, const uint8_t* params, uint num_params, uint reply_params, Status& status) {
    send_request(servo_id, uart, duplexer, instruction, params, num_params);
    return receive(servo_id, reply_params + 2, uart, duplexer, timeout, status);
  }

  uint8_t STSServo::checksum(uint8_t id, uint8_t length, uint8_t instruction, const uint8_t* params, uint num_params) {
    // The ones' complement of the sum of everything after the header
    uint sum = id + length + instruction;
    for(uint i = 0; i < num_params; i++) {
      sum += params[i];
    }
    return ~sum & 0xFF;
  }

  uint STSServo::make_packet(uint8_t id, uint8_t instruction, const uint8_t* params, uint num_params, uint8_t* packet) {
    if(num_params > MAX_REQUEST_PARAMS) {
      panic("Too many parameters for one packet. The most is %u", MAX_REQUEST_PARAMS);
    }

    // Two header bytes, the ID, the length, the instruction, its parameters and a checksum. The length
    // counts the instruction, the parameters and the checksum.
    uint8_t length = num_params + 2;
    packet[0] = PACKET_HEADER;
    packet[1] = PACKET_HEADER;
    packet[2] = id;
    packet[3] = length;
    packet[4] = instruction;
    if(num_params > 0) {
      memcpy(&packet[5], params, num_params);
    }
    packet[5 + num_params] = checksum(id, length, instruction, params, num_params);
    return num_params + 6;
  }

  void STSServo::send_packet(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, uint8_t instruction, const uint8_t* params, uint num_params) {
    uint8_t packet[MAX_PACKET_SIZE];
    uint size = make_packet(id, instruction, params, num_params, packet);

    duplexer.send_on_data();    // Switch to sending data

    // Clear out the receive FIFO of anything not in reply to this request
    while(uart_is_readable(uart)) {
      uart_getc(uart);
    }

    uart_write_blocking(uart, packet, size);
  }

  void STSServo::send_request(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, uint8_t instruction, const uint8_t* params, uint num_params) {
    uint8_t packet[MAX_PACKET_SIZE];
    uint size = make_packet(id, instruction, params, num_params, packet);
    duplexer.send_then_receive(uart, packet, size);
  }

  STSServo::Reply STSServo::receive(uint8_t expected_id, uint8_t expected_length, uart_inst_t* uart, Duplexer& duplexer, float timeout, Status& status) {
    absolute_time_t end = make_timeout_time_ms((uint32_t)(1000.0f * timeout + 0.5f));

    // Gather bytes until they hold a valid reply, or the time runs out
    uint8_t buffer[MAX_PACKET_SIZE * 4];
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

      if(find_packet(buffer, count, expected_id, expected_length, status)) {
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

  bool STSServo::reply_at(const uint8_t* buffer, uint count, uint start, uint8_t expected_id, Status& status) {
    if(start + 3 > count) {
      return false;
    }
    uint8_t id = buffer[start];
    uint8_t length = buffer[start + 1];
    uint end = start + 2 + length;

    // Check if the reply arrived whole and its checksum matches. An ID of 0xFF is the header continuing.
    if(id == PACKET_HEADER || length < 2 || length > MAX_REPLY_PARAMS + 2 || end > count) {
      return false;
    }
    uint8_t error = buffer[start + 2];
    uint num_params = length - 2;
    if(buffer[end - 1] != checksum(id, length, error, &buffer[start + 3], num_params) || id != expected_id) {
      return false;
    }

    status.id = id;
    status.error = error;
    status.num_params = num_params;
    memcpy(status.params, &buffer[start + 3], num_params);
    return true;
  }

  bool STSServo::find_packet(const uint8_t* buffer, uint count, uint8_t expected_id, uint8_t expected_length, Status& status) {
    // Try each place a header could start, so a stray byte or a bad packet does not hide a good one
    for(uint start = 0; start + 1 < count; start++) {
      if(buffer[start] == PACKET_HEADER && buffer[start + 1] == PACKET_HEADER && reply_at(buffer, count, start + 2, expected_id, status)) {
        return true;
      }
    }

    // A servo can start replying before the switch to receive, losing one or both header bytes, so accept a
    // reply at the start whose ID and length are the ones expected
    for(uint start = 0; start < 2; start++) {
      if(start == 1 && (count == 0 || buffer[0] != PACKET_HEADER)) {
        continue;
      }
      if(start + 1 < count && buffer[start] == expected_id && buffer[start + 1] == expected_length &&
         reply_at(buffer, count, start, expected_id, status)) {
        return true;
      }
    }
    return false;
  }


  //--------------------------------------------------
  // STSServoBroadcaster
  //--------------------------------------------------
  STSServoBroadcaster::STSServoBroadcaster(uart_inst_t* uart, Duplexer& duplexer, float timeout)
    : servo(STSServo::BROADCAST_ID, uart, duplexer, timeout) {
  }

  void STSServoBroadcaster::enable_all() {
    servo.enable();
  }

  void STSServoBroadcaster::disable_all() {
    servo.disable();
  }

  void STSServoBroadcaster::drive_all_at(float speed) {
    servo.drive_at(speed);
  }


  //--------------------------------------------------
  // SCSServo
  //--------------------------------------------------
  // An SC09's range of 300 degrees, which other SCS servos may not share
  const STSServo::Series SCSServo::SCS_SERIES = { true, ADDR_SCS_LOCK, 512, 1023, 300.0f / 1024.0f };

  SCSServo::SCSServo(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, float timeout)
    : STSServo(id, uart, duplexer, timeout, SCS_SERIES) {
  }

  bool SCSServo::init() {
    if(!STSServo::init()) {
      return false;
    }

    // Check if the servo is in position mode, so its angle limits are its own and not wheel mode's zeroes
    if(servo_id != BROADCAST_ID && current_mode == SERVO_MODE) {
      uint8_t data[4];
      if(read(ADDR_MIN_ANGLE_LIMIT, data, 4)) {
        position_limits[0] = get_u16(&data[0]);
        position_limits[1] = get_u16(&data[2]);
      }
    }
    return true;
  }

  std::optional<uint8_t> SCSServo::mode() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot read the mode when broadcasting");
    }

    uint8_t data[4];
    if(!read(ADDR_MIN_ANGLE_LIMIT, data, 4)) {
      return std::nullopt;
    }
    return get_u16(&data[0]) == 0 && get_u16(&data[2]) == 0 ? MOTOR_MODE : SERVO_MODE;
  }

  bool SCSServo::move_to(float angle, float duration) {
    int ms = (int)(1000.0f * duration + 0.5f);
    if(ms < 0 || ms > (int)GOAL_TIME_MAX) {
      panic("duration out of range. Expected 0.0s to %ss", FloatRepr(GOAL_TIME_MAX / 1000.0f).c_str());
    }

    int position = angle_to_position(angle);
    if(!switch_mode(SERVO_MODE)) {
      return false;
    }

    // Write the goal position and time, then turn the torque on. The servo only keeps to the time when
    // the goal speed is 0.
    uint8_t goal[6] = {};
    put_u16(&goal[0], position);
    put_u16(&goal[2], ms);
    if(!write(ADDR_GOAL_POSITION, goal, sizeof(goal)) || !enable_if_disabled()) {
      return false;
    }

    // The degree sign is written as its UTF-8 bytes
    logging::info("[Servo%u] Moving to %s\xc2\xb0 in %ss\n", servo_id,
                  FloatRepr(position_to_angle(position)).c_str(), FloatRepr(ms / 1000.0f).c_str());
    return true;
  }

  bool SCSServo::drive_at(float speed) {
    speed = std::clamp(speed, -1.0f, 1.0f);
    int value = (int)(speed * PWM_MAX + (speed >= 0.0f ? 0.5f : -0.5f));

    if(!switch_mode(MOTOR_MODE)) {
      return false;
    }
    if(!write_drive(0, value) || !enable_if_disabled()) {
      return false;
    }

    if(value == 0) {
      logging::info("[Servo%u] Stop driving\n", servo_id);
    }
    else {
      logging::info("[Servo%u] Driving at %s\n", servo_id, FloatRepr(speed).c_str());
    }
    return true;
  }

  std::optional<float> SCSServo::angle_offset() {
    panic("SCS servos have no angle offset");
  }

  bool SCSServo::set_angle_offset(float) {
    panic("SCS servos have no angle offset");
  }

  bool SCSServo::set_angle_limits(float lower, float upper) {
    if(!STSServo::set_angle_limits(lower, upper)) {
      return false;
    }
    int lower_pos = angle_to_position(lower);
    int upper_pos = angle_to_position(upper);
    position_limits[0] = std::min(lower_pos, upper_pos);
    position_limits[1] = upper_pos;

    if(servo_id != BROADCAST_ID) {
      current_mode.reset();
    }
    return true;
  }

  bool SCSServo::write_goal(int position) {
    uint8_t goal[6] = {};
    put_u16(&goal[0], position);
    return write(ADDR_GOAL_POSITION, goal, sizeof(goal));
  }

  bool SCSServo::write_drive(uint8_t, int value) {
    uint8_t data[2];
    put_u16(data, to_sign_magnitude(-value, LOAD_SIGN_BIT));
    return write(ADDR_GOAL_TIME, data, 2);
  }

  bool SCSServo::switch_mode(uint8_t mode) {
    if(servo_id == BROADCAST_ID || current_mode != mode) {
      uint8_t limits[4] = {};
      if(mode == SERVO_MODE) {
        put_u16(&limits[0], position_limits[0]);
        put_u16(&limits[2], position_limits[1]);
      }
      if(!disable() || !write_eeprom(ADDR_MIN_ANGLE_LIMIT, limits, 4)) {
        return false;
      }
      if(servo_id != BROADCAST_ID) {
        current_mode = mode;
      }
    }
    return true;
  }


  //--------------------------------------------------
  // SCSServoBroadcaster
  //--------------------------------------------------
  SCSServoBroadcaster::SCSServoBroadcaster(uart_inst_t* uart, Duplexer& duplexer, float timeout)
    : servo(STSServo::BROADCAST_ID, uart, duplexer, timeout) {
  }

  void SCSServoBroadcaster::enable_all() {
    servo.enable();
  }

  void SCSServoBroadcaster::disable_all() {
    servo.disable();
  }

  void SCSServoBroadcaster::move_all_to(float angle, float duration) {
    servo.move_to(angle, duration);
  }

  void SCSServoBroadcaster::drive_all_at(float speed) {
    servo.drive_at(speed);
  }

}
