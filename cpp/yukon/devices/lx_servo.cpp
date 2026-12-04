// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include <algorithm>
#include <cstring>
#include "pico/stdlib.h"
#include "lx_servo.hpp"
#include "../float_repr.hpp"
#include "../logging.hpp"

namespace pimoroni {

  //--------------------------------------------------
  // Parameter packing
  //--------------------------------------------------
  namespace {
    // Write a 16-bit value into params, low byte first, as the servo expects
    void pack_u16(uint8_t* params, uint16_t value) {
      params[0] = value & 0xFF;
      params[1] = value >> 8;
    }

    uint16_t unpack_u16(const uint8_t* payload) {
      return payload[0] | (payload[1] << 8);
    }
  }


  //--------------------------------------------------
  // LXServo
  //--------------------------------------------------
  LXServo::LXServo(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, float timeout)
    : servo_id(id)
    , uart(uart)
    , duplexer(duplexer)
    , timeout(timeout) {
    if(id > BROADCAST_ID) {
      panic("id out of range. Expected 0 to %u", BROADCAST_ID);
    }

    if(timeout <= 0.0f) {
      panic("timeout out or range. Expected greater than 0");
    }
  }

  bool LXServo::init() {
    if(servo_id == BROADCAST_ID) {
      return true;
    }

    logging::info("> Searching for Serial Servo #%u ... ", servo_id);

    if(!verify_id()) {
      return false;
    }

    logging::info("found\n");

    // Leave the mode unknown if it could not be read, so the next move sets it
    uint8_t mode;
    float speed;
    current_mode = read_mode_and_speed(mode, speed) ? mode : UNKNOWN_MODE;
    return true;
  }

  bool LXServo::detect(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, float timeout) {
    if(id == BROADCAST_ID) {
      panic("cannot detect using the broadcast ID");
    }

    send_request(id, uart, duplexer, SERVO_ID_READ, nullptr, 0);
    uint8_t received;
    Reply reply = receive(id, uart, duplexer, timeout, &received, 1);
    if(reply == Reply::INVALID) {
      logging::warn("Serial Servo #%u gave an invalid reply when asked for its ID\n", id);
    }
    return reply == Reply::VALID;
  }

  bool LXServo::verify_id() {
    check_not_broadcast("verify the ID");

    request(SERVO_ID_READ);
    uint8_t received;
    Reply reply = receive(&received, 1);
    if(reply == Reply::NONE) {
      logging::warn("[Servo%u] Cannot find servo\n", servo_id);
    }
    else if(reply == Reply::INVALID) {
      logging::warn("[Servo%u] Gave an invalid reply when asked for its ID\n", servo_id);
    }
    return reply == Reply::VALID;
  }

  bool LXServo::change_id(uint8_t new_id) {
    check_not_broadcast("change ID");

    if(new_id >= BROADCAST_ID) {
      panic("id out of range. Expected 0 to %u", BROADCAST_ID - 1);
    }

    logging::info("[Servo%u] Changing ID to %u ... ", servo_id, new_id);

    send(SERVO_ID_WRITE, &new_id, 1);
    servo_id = new_id;

    if(!verify_id()) {
      return false;
    }

    logging::info("success\n");
    return true;
  }

  void LXServo::enable() {
    uint8_t load = 1;
    send(SERVO_LOAD_OR_UNLOAD_WRITE, &load, 1);
  }

  void LXServo::disable() {
    uint8_t load = 0;
    send(SERVO_LOAD_OR_UNLOAD_WRITE, &load, 1);
  }

  std::optional<bool> LXServo::is_enabled() {
    check_not_broadcast("read the enabled state");

    request(SERVO_LOAD_OR_UNLOAD_READ);
    uint8_t received;
    if(receive(&received, 1) != Reply::VALID) {
      return std::nullopt;
    }
    return received == 1;
  }

  std::optional<uint8_t> LXServo::mode() {
    check_not_broadcast("read the mode");

    uint8_t mode;
    float speed;
    if(!read_mode_and_speed(mode, speed)) {
      return std::nullopt;
    }
    return mode;
  }

  void LXServo::move_to(float angle, float duration) {
    if(servo_id == BROADCAST_ID || current_mode != SERVO_MODE) {
      switch_to_servo_mode();
    }

    int position = (int)(((angle / 90.0f) * 360.0f) + 500.0f);
    position = std::clamp(position, 0, 1000);

    int ms = (int)(1000.0f * duration + 0.5f);
    if(ms < 0 || ms > 30000) {
      panic("duration out of range. Expected 0.0s to 30.0s");
    }

    uint8_t params[4];
    pack_u16(&params[0], position);
    pack_u16(&params[2], ms);
    send(SERVO_MOVE_TIME_WRITE, params, 4);

    // The degree sign is written as its UTF-8 bytes
    logging::info("[Servo%u] Moving to %s\xc2\xb0 in %ss\n", servo_id,
                  FloatRepr((position - 500) * 90 / 360.0f).c_str(), FloatRepr(duration).c_str());
  }

  void LXServo::queue_move(float angle, float duration) {
    int position = (int)(((angle / 90.0f) * 360.0f) + 500.0f);
    position = std::clamp(position, 0, 1000);

    int ms = (int)(1000.0f * duration + 0.5f);
    if(ms < 0 || ms > 30000) {
      panic("duration out of range. Expected 0.0s to 30.0s");
    }

    uint8_t params[4];
    pack_u16(&params[0], position);
    pack_u16(&params[2], ms);
    send(SERVO_MOVE_TIME_WAIT_WRITE, params, 4);

    logging::info("[Servo%u] Queued movement to %s\xc2\xb0 in %ss\n", servo_id,
                  FloatRepr((position - 500) * 90 / 360.0f).c_str(), FloatRepr(duration).c_str());
  }

  void LXServo::start_queued() {
    if(servo_id == BROADCAST_ID || current_mode != SERVO_MODE) {
      switch_to_servo_mode();
    }

    send(SERVO_MOVE_START);
  }

  void LXServo::drive_at(float speed) {
    int value = (int)(speed * 1000.0f);
    value = std::clamp(value, -1000, 1000);

    uint8_t params[4] = { MOTOR_MODE, 0 };
    pack_u16(&params[2], (uint16_t)(int16_t)value);
    send(SERVO_OR_MOTOR_MODE_WRITE, params, 4);

    if(servo_id != BROADCAST_ID) {
      current_mode = MOTOR_MODE;
    }

    if(value == 0) {
      logging::info("[Servo%u] Stop driving\n", servo_id);
    }
    else {
      logging::info("[Servo%u] Driving at %s\n", servo_id, FloatRepr(value / 1000.0f).c_str());
    }
  }

  std::optional<LXServo::Move> LXServo::last_move() {
    check_not_broadcast("read the last move");

    request(SERVO_MOVE_TIME_READ);
    uint8_t received[4];
    if(receive(received, 4) != Reply::VALID) {
      return std::nullopt;
    }

    float angle = (((int)unpack_u16(&received[0]) - 500) / 360.0f) * 90.0f;
    float duration = unpack_u16(&received[2]) / 1000.0f;
    return Move{ angle, duration };
  }

  std::optional<float> LXServo::last_speed() {
    check_not_broadcast("read the last speed");

    uint8_t mode;
    float speed;
    if(!read_mode_and_speed(mode, speed)) {
      return std::nullopt;
    }
    return speed;
  }

  void LXServo::stop() {
    if(servo_id == BROADCAST_ID) {
      send(SERVO_MOVE_STOP);
      logging::info("[Servo%u] Stop moving\n", servo_id);
      drive_at(0.0f);
    }
    else {
      if(current_mode == SERVO_MODE) {
        send(SERVO_MOVE_STOP);
        logging::info("[Servo%u] Stop moving\n", servo_id);
      }
      else {
        drive_at(0.0f);
      }
    }
  }

  std::optional<bool> LXServo::is_led_on() {
    check_not_broadcast("read the LED state");

    request(SERVO_LED_CTRL_READ);
    uint8_t received;
    if(receive(&received, 1) != Reply::VALID) {
      return std::nullopt;
    }
    return received == 0;   // LED state is inverted
  }

  void LXServo::set_led(bool value) {
    uint8_t off = value ? 0 : 1;  // LED state is inverted
    send(SERVO_LED_CTRL_WRITE, &off, 1);
  }

  std::optional<float> LXServo::read_angle() {
    check_not_broadcast("read the angle");

    request(SERVO_POS_READ);
    uint8_t received[2];
    if(receive(received, 2) != Reply::VALID) {
      return std::nullopt;
    }

    int16_t position = (int16_t)unpack_u16(received);  // Angle reports full 360 degree range as signed
    return ((position - 500) / 360.0f) * 90.0f;
  }

  std::optional<float> LXServo::read_voltage() {
    check_not_broadcast("read the voltage");

    request(SERVO_VIN_READ);
    uint8_t received[2];
    if(receive(received, 2) != Reply::VALID) {
      return std::nullopt;
    }
    return unpack_u16(received) / 1000.0f;
  }

  std::optional<uint8_t> LXServo::read_temperature() {
    check_not_broadcast("read the temperature");

    request(SERVO_TEMP_READ);
    uint8_t received;
    if(receive(&received, 1) != Reply::VALID) {
      return std::nullopt;
    }
    return received;
  }

  std::optional<float> LXServo::angle_offset() {
    check_not_broadcast("read the angle offset");

    request(SERVO_ANGLE_OFFSET_READ);
    uint8_t received;
    if(receive(&received, 1) != Reply::VALID) {
      return std::nullopt;
    }
    return ((int8_t)received / 360.0f) * 90.0f;
  }

  void LXServo::try_angle_offset(float offset) {
    int int_offset = (int)((offset / 90.0f) * 360.0f);
    int_offset = std::clamp(int_offset, -125, 125);

    uint8_t param = (uint8_t)(int8_t)int_offset;
    send(SERVO_ANGLE_OFFSET_ADJUST, &param, 1);
  }

  void LXServo::save_angle_offset() {
    send(SERVO_ANGLE_OFFSET_WRITE);
  }

  std::optional<LXServo::Limits> LXServo::angle_limits() {
    check_not_broadcast("read the angle limits");

    request(SERVO_ANGLE_LIMIT_READ);
    uint8_t received[4];
    if(receive(received, 4) != Reply::VALID) {
      return std::nullopt;
    }

    float lower_limit = (((int)unpack_u16(&received[0]) - 500) / 360.0f) * 90.0f;
    float upper_limit = (((int)unpack_u16(&received[2]) - 500) / 360.0f) * 90.0f;
    return Limits{ lower_limit, upper_limit };
  }

  std::optional<LXServo::Limits> LXServo::voltage_limits() {
    check_not_broadcast("read the voltage limits");

    request(SERVO_VIN_LIMIT_READ);
    uint8_t received[4];
    if(receive(received, 4) != Reply::VALID) {
      return std::nullopt;
    }

    float lower_limit = unpack_u16(&received[0]) / 1000.0f;
    float upper_limit = unpack_u16(&received[2]) / 1000.0f;
    return Limits{ lower_limit, upper_limit };
  }

  std::optional<uint8_t> LXServo::temperature_limit() {
    check_not_broadcast("read the temperature limit");

    request(SERVO_TEMP_MAX_LIMIT_READ);
    uint8_t received;
    if(receive(&received, 1) != Reply::VALID) {
      return std::nullopt;
    }
    return received;
  }

  void LXServo::set_angle_limits(float lower, float upper) {
    int lower_pos = (int)(((lower / 90.0f) * 360.0f) + 500.0f);
    lower_pos = std::max(lower_pos, 0);
    int upper_pos = (int)(((upper / 90.0f) * 360.0f) + 500.0f);
    upper_pos = std::clamp(upper_pos, 0, 1000);
    lower_pos = std::min(lower_pos, upper_pos);

    uint8_t params[4];
    pack_u16(&params[0], lower_pos);
    pack_u16(&params[2], upper_pos);
    send(SERVO_ANGLE_LIMIT_WRITE, params, 4);
  }

  void LXServo::set_voltage_limits(float lower, float upper) {
    int lower_mv = (int)(lower * 1000.0f);
    lower_mv = std::max(lower_mv, 4500);
    int upper_mv = (int)(upper * 1000.0f);
    upper_mv = std::clamp(upper_mv, 4500, 14000);   // Servos from the factory had 14V set
    lower_mv = std::min(lower_mv, upper_mv);

    uint8_t params[4];
    pack_u16(&params[0], lower_mv);
    pack_u16(&params[2], upper_mv);
    send(SERVO_VIN_LIMIT_WRITE, params, 4);
  }

  void LXServo::set_temperature_limit(int limit) {
    uint8_t param = std::clamp(limit, 50, 100);
    send(SERVO_TEMP_MAX_LIMIT_WRITE, &param, 1);
  }

  std::optional<uint8_t> LXServo::fault_config() {
    check_not_broadcast("read the fault configuration");

    request(SERVO_LED_ERROR_READ);
    uint8_t received;
    if(receive(&received, 1) != Reply::VALID) {
      return std::nullopt;
    }
    return received;
  }

  void LXServo::configure_faults(uint8_t conditions) {
    conditions &= OVER_TEMPERATURE | OVER_VOLTAGE | OVER_LOADED;
    send(SERVO_LED_ERROR_WRITE, &conditions, 1);
  }

  void LXServo::switch_to_servo_mode() {
    uint8_t params[4] = { SERVO_MODE, 0, 0, 0 };
    send(SERVO_OR_MOTOR_MODE_WRITE, params, 4);

    if(servo_id != BROADCAST_ID) {
      current_mode = SERVO_MODE;
    }
  }

  bool LXServo::read_mode_and_speed(uint8_t& mode, float& speed) {
    request(SERVO_OR_MOTOR_MODE_READ);
    uint8_t received[4];
    if(receive(received, 4) != Reply::VALID) {
      return false;
    }

    mode = received[0] == 1 ? MOTOR_MODE : SERVO_MODE;
    speed = (int16_t)unpack_u16(&received[2]) / 1000.0f;
    return true;
  }

  void LXServo::check_not_broadcast(const char* action) const {
    if(servo_id == BROADCAST_ID) {
      panic("cannot %s when broadcasting", action);
    }
  }

  void LXServo::send(const Command& command, const uint8_t* params, uint num_params) {
    send(servo_id, uart, duplexer, command, params, num_params);
  }

  void LXServo::request(const Command& command) {
    send_request(servo_id, uart, duplexer, command, nullptr, 0);
  }

  LXServo::Reply LXServo::receive(uint8_t* payload, uint payload_length) {
    return receive(servo_id, uart, duplexer, timeout, payload, payload_length);
  }

  uint8_t LXServo::checksum(const uint8_t* frame) {
    // [From the LX protocol datasheet]
    // Checksum = ~(ID + Length + Cmd + Prm1 + ... PrmN)
    // If the sum exceeds 255, only its lowest byte is used
    uint sum = 0;
    uint last = frame[FRAME_LENGTH_INDEX] + 2;
    for(uint i = 2; i < last; i++) {
      sum += frame[i];
    }
    return ~sum & 0xFF;
  }

  uint LXServo::make_frame(uint8_t id, const Command& command, const uint8_t* params, uint num_params, uint8_t* frame) {
    if(num_params != command.length - 3u) {
      panic("Command %u takes %u parameters, not %u", command.value, command.length - 3u, num_params);
    }

    // Build the frame, of two header bytes, the ID, the length, the command, its parameters and a checksum
    frame[0] = FRAME_HEADER;
    frame[1] = FRAME_HEADER;
    frame[2] = id;
    frame[3] = command.length;
    frame[4] = command.value;
    if(num_params > 0) {
      memcpy(&frame[5], params, num_params);
    }
    uint size = command.length + 3;
    frame[size - 1] = checksum(frame);
    return size;
  }

  void LXServo::send(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, const Command& command, const uint8_t* params, uint num_params) {
    uint8_t frame[FRAME_MAX_SIZE];
    uint size = make_frame(id, command, params, num_params, frame);

    duplexer.send_on_data();    // Switch to sending data

    // Clear out the receive FIFO since we are now in send mode
    while(uart_is_readable(uart)) {
      uart_getc(uart);
    }

    uart_write_blocking(uart, frame, size);
  }

  void LXServo::send_request(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, const Command& command, const uint8_t* params, uint num_params) {
    uint8_t frame[FRAME_MAX_SIZE];
    uint size = make_frame(id, command, params, num_params, frame);
    duplexer.send_then_receive(uart, frame, size);
  }

  LXServo::Reply LXServo::receive(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, float timeout, uint8_t* payload, uint payload_length) {
    absolute_time_t end = make_timeout_time_ms((uint32_t)(1000.0f * timeout + 0.5f));

    // Wait for data to start coming in
    uint8_t byte;
    while(!read_bus_byte(uart, byte)) {
      if(time_reached(end)) {
        duplexer.send_on_data();
        return Reply::NONE;
      }
    }

    // Gather the reply's bytes until a valid frame is found, the bus has been quiet for longer than a
    // reply can pause, or the time runs out
    uint8_t buffer[FRAME_MAX_SIZE * 2];
    uint count = 0;
    bool have_byte = true;
    absolute_time_t last_byte = get_absolute_time();
    Reply reply = Reply::INVALID;
    while(!time_reached(end)) {
      if(!have_byte && !read_bus_byte(uart, byte)) {
        if(absolute_time_diff_us(last_byte, get_absolute_time()) > FRAME_GAP_US) {
          break;
        }
        continue;
      }
      have_byte = false;

      // Check if the buffer is full, which only bytes that are not a frame can cause, and drop the oldest
      if(count == sizeof(buffer)) {
        memmove(buffer, &buffer[1], --count);
      }
      buffer[count++] = byte;
      last_byte = get_absolute_time();

      uint used;
      if(find_frame(buffer, count, id, payload_length, payload, used)) {
        reply = Reply::VALID;
        break;
      }

      // Drop the bytes that can never be part of a frame
      count -= used;
      memmove(buffer, &buffer[used], count);
    }

    busy_wait_until(delayed_by_us(last_byte, REPLY_QUIET_US));
    duplexer.send_on_data();    // Switch back to send mode
    return reply;
  }

  bool LXServo::find_frame(const uint8_t* buffer, uint count, uint8_t id, uint payload_length, uint8_t* payload, uint& used) {
    // Try each place in the buffer that a frame could start, oldest first
    uint start = 0;
    while(start + FRAME_LENGTH_INDEX < count) {
      // Check if a header starts here, followed by a length that a reply can have
      uint length = buffer[start + FRAME_LENGTH_INDEX];
      if(buffer[start] != FRAME_HEADER || buffer[start + 1] != FRAME_HEADER || length < 3 || length > FRAME_MAX_LENGTH) {
        start++;
        continue;
      }

      // Check if the rest of this frame is still to arrive
      uint end = start + length + 3;
      if(end > count) {
        break;
      }

      // Check if the frame is intact, from the expected servo, and carries the expected amount of data
      const uint8_t* frame = &buffer[start];
      if(checksum(frame) == frame[length + 2] && frame[2] == id && length - 3 == payload_length) {
        memcpy(payload, &frame[5], payload_length);
        used = end;
        return true;
      }

      start++;
    }

    used = start;
    return false;
  }


  //--------------------------------------------------
  // LXServoBroadcaster
  //--------------------------------------------------
  LXServoBroadcaster::LXServoBroadcaster(uart_inst_t* uart, Duplexer& duplexer, float timeout)
    : servo(LXServo::BROADCAST_ID, uart, duplexer, timeout) {
  }

  void LXServoBroadcaster::enable_all() {
    servo.enable();
  }

  void LXServoBroadcaster::disable_all() {
    servo.disable();
  }

  void LXServoBroadcaster::move_all_to(float angle, float duration) {
    servo.move_to(angle, duration);
  }

  void LXServoBroadcaster::queue_move_all(float angle, float duration) {
    servo.queue_move(angle, duration);
  }

  void LXServoBroadcaster::start_all_queued() {
    servo.start_queued();
  }

  void LXServoBroadcaster::drive_all_at(float speed) {
    servo.drive_at(speed);
  }

  void LXServoBroadcaster::stop_all() {
    servo.stop();
  }

  void LXServoBroadcaster::set_all_leds(bool value) {
    servo.set_led(value);
  }

  void LXServoBroadcaster::try_all_angle_offsets(float offset) {
    servo.try_angle_offset(offset);
  }

  void LXServoBroadcaster::save_all_angle_offsets() {
    servo.save_angle_offset();
  }

  void LXServoBroadcaster::set_all_angle_limits(float lower, float upper) {
    servo.set_angle_limits(lower, upper);
  }

  void LXServoBroadcaster::set_all_voltage_limits(float lower, float upper) {
    servo.set_voltage_limits(lower, upper);
  }

  void LXServoBroadcaster::set_all_temperature_limits(int upper) {
    servo.set_temperature_limit(upper);
  }

  void LXServoBroadcaster::configure_all_faults(uint8_t conditions) {
    servo.configure_faults(conditions);
  }

}
