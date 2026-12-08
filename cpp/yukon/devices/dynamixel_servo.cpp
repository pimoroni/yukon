// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include <algorithm>
#include <cmath>
#include <cstring>
#include "pico/stdlib.h"
#include "dynamixel_servo.hpp"
#include "../float_repr.hpp"
#include "../logging.hpp"

namespace pimoroni {

  //--------------------------------------------------
  // AXServo
  //--------------------------------------------------
  AXServo::AXServo(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, float timeout)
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

  bool AXServo::init() {
    if(servo_id == BROADCAST_ID) {
      return true;
    }

    logging::info("> Searching for Serial Servo #%u ... ", servo_id);

    if(!verify_id()) {
      return false;
    }

    logging::info("found\n");

    // Equal angle limits at -150 degrees mean the servo is in motor mode. A failed read leaves it in
    // servo mode, as the Python library does.
    std::optional<Limits> limits = angle_limits();
    current_mode = (limits && limits->lower == -150.0f && limits->upper == -150.0f) ? MOTOR_MODE : SERVO_MODE;
    return true;
  }

  bool AXServo::detect(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, float timeout) {
    if(id == BROADCAST_ID) {
      panic("cannot detect using the broadcast ID");
    }

    send_request(id, uart, duplexer, INST_PING, nullptr, 0);
    Status status;
    Reply reply = receive(id, false, uart, duplexer, timeout, 0, status);
    if(reply == Reply::INVALID) {
      logging::warn("Serial Servo #%u gave an invalid reply\n", id);
      return false;
    }
    if(reply == Reply::VALID && status.id != id) {
      logging::warn("Serial Servo #%u got a reply from Serial Servo #%u\n", id, status.id);
      return false;
    }
    return reply == Reply::VALID;
  }

  bool AXServo::verify_id() {
    check_not_broadcast("verify the ID");

    send_request(servo_id, uart, duplexer, INST_PING, nullptr, 0);
    Status status;
    Reply reply = receive(servo_id, false, uart, duplexer, timeout, 0, status);
    if(reply == Reply::NONE) {
      logging::warn("[Servo%u] Cannot find servo\n", servo_id);
      return false;
    }
    if(reply == Reply::INVALID) {
      logging::warn("[Servo%u] Gave an invalid reply\n", servo_id);
      return false;
    }
    if(status.id != servo_id) {
      logging::warn("[Servo%u] Incorrectly reported its ID as %u\n", servo_id, status.id);
      return false;
    }
    return true;
  }

  bool AXServo::change_id(uint8_t new_id) {
    check_not_broadcast("change ID");

    if(new_id >= BROADCAST_ID) {
      panic("id out of range. Expected 0 to %u", BROADCAST_ID - 1);
    }

    logging::info("[Servo%u] Changing ID to %u ... ", servo_id, new_id);

    uint8_t params[] = { REG_ID, new_id };
    if(!write(INST_WRITE, params, 2)) {
      return false;
    }
    servo_id = new_id;

    if(!verify_id()) {
      return false;
    }

    logging::info("success\n");
    return true;
  }

  bool AXServo::enable() {
    uint8_t params[] = { TORQUE_ENABLE, 1 };
    return write(INST_WRITE, params, 2);
  }

  bool AXServo::disable() {
    uint8_t params[] = { TORQUE_ENABLE, 0 };
    return write(INST_WRITE, params, 2);
  }

  std::optional<bool> AXServo::is_enabled() {
    check_not_broadcast("read the enabled state");

    uint8_t data;
    if(!read(TORQUE_ENABLE, &data, 1)) {
      return std::nullopt;
    }
    return data != 0;
  }

  std::optional<uint8_t> AXServo::mode() {
    check_not_broadcast("read the mode");

    std::optional<Limits> limits = angle_limits();
    if(!limits) {
      return std::nullopt;
    }
    return (limits->lower == -150.0f && limits->upper == -150.0f) ? MOTOR_MODE : SERVO_MODE;
  }

  bool AXServo::move(float angle, float deg_per_sec, bool queued) {
    // Each unit of the speed register is about 0.666 degrees per second, and 0 is the servo's fastest
    int raw_speed = (int)(deg_per_sec / 0.666f);
    raw_speed = std::clamp(raw_speed, 0, 1023);

    angle = std::clamp(angle, -150.0f, 150.0f);
    uint16_t raw_goal = degrees_to_raw(angle);

    uint8_t params[] = {
      GOAL_POS,
      (uint8_t)(raw_goal & 0xFF), (uint8_t)(raw_goal >> 8),
      (uint8_t)(raw_speed & 0xFF), (uint8_t)(raw_speed >> 8)
    };
    bool written = write(queued ? INST_REG_WRITE : INST_WRITE, params, 5);

    // The degree sign is written as its UTF-8 bytes
    logging::debug("[Servo%u] %s to %s\xc2\xb0 at %s \xc2\xb0/s\n", servo_id, queued ? "Queued move" : "Moving",
                   FloatRepr(((raw_goal / 1023.0f) * 300.0f) - 150.0f).c_str(), FloatRepr(raw_speed * 0.666f).c_str());
    return written;
  }

  bool AXServo::move_to(float angle, float deg_per_sec) {
    if(servo_id == BROADCAST_ID || current_mode != SERVO_MODE) {
      if(!switch_to_servo_mode()) {
        return false;
      }
    }

    return move(angle, deg_per_sec, false);
  }

  bool AXServo::queue_move(float angle, float deg_per_sec) {
    return move(angle, deg_per_sec, true);
  }

  bool AXServo::start_queued() {
    if(servo_id == BROADCAST_ID || current_mode != SERVO_MODE) {
      if(!switch_to_servo_mode()) {
        return false;
      }
    }

    return write(INST_ACTION, nullptr, 0);
  }

  bool AXServo::drive_at(float speed) {
    if(servo_id == BROADCAST_ID || current_mode == SERVO_MODE) {
      if(!switch_to_motor_mode()) {
        return false;
      }
    }

    uint16_t raw_speed = speed_to_raw(speed);
    uint8_t params[] = { GOAL_SPEED, (uint8_t)(raw_speed & 0xFF), (uint8_t)(raw_speed >> 8) };
    bool written = write(INST_WRITE, params, 3);

    if(raw_speed == 0) {
      logging::info("[Servo%u] Stop driving\n", servo_id);
    }
    else {
      logging::info("[Servo%u] Driving at %s\n", servo_id, FloatRepr(raw_speed / 1023.0f).c_str());
    }
    return written;
  }

  std::optional<AXServo::Move> AXServo::last_move() {
    check_not_broadcast("read the last move");

    uint8_t data[4];
    if(!read(GOAL_POS, data, 4)) {
      return std::nullopt;
    }

    uint16_t raw_pos = data[0] | (data[1] << 8);
    uint16_t raw_speed = data[2] | (data[3] << 8);

    // Round the angle to one decimal place, as the Python library does
    float angle = nearbyintf((((raw_pos / 1023.0f) * 300.0f) - 150.0f) * 10.0f) / 10.0f;
    return Move{ angle, raw_speed * 0.666f };
  }

  std::optional<float> AXServo::last_speed() {
    check_not_broadcast("read the last speed");

    uint8_t data[2];
    if(!read(GOAL_SPEED, data, 2)) {
      return std::nullopt;
    }
    return raw_to_speed(data[0] | (data[1] << 8));
  }

  bool AXServo::stop() {
    if(servo_id == BROADCAST_ID) {
      panic("cannot stop all when broadcasting");     // The Dynamixel protocol has no neat way to do this
    }

    if(current_mode != SERVO_MODE) {
      return drive_at(0.0f);
    }

    // Read the current position, trying again if a read fails, since stopping must not give up on one
    std::optional<float> angle;
    for(uint attempt = 0; attempt < 3 && !angle; attempt++) {
      angle = read_angle();
    }
    if(!angle) {
      logging::warn("[Servo%u] Gave an invalid reply\n", servo_id);
      return false;
    }

    // Make the target position be the current position
    bool written = move_to(*angle, 0.0f);
    logging::info("[Servo%u] Stop moving\n", servo_id);
    return written;
  }

  std::optional<bool> AXServo::is_led_on() {
    check_not_broadcast("read the LED state");

    uint8_t data;
    if(!read(LED, &data, 1)) {
      return std::nullopt;
    }
    return data != 0;
  }

  bool AXServo::set_led(bool value) {
    uint8_t params[] = { LED, value ? (uint8_t)1 : (uint8_t)0 };
    return write(INST_WRITE, params, 2);
  }

  std::optional<float> AXServo::read_angle() {
    check_not_broadcast("read the angle");

    uint8_t data[2];
    if(!read(ADDR_PRESENT_POS, data, 2)) {
      return std::nullopt;
    }
    return raw_to_degrees(data[0] | (data[1] << 8));
  }

  std::optional<float> AXServo::read_voltage() {
    check_not_broadcast("read the voltage");

    uint8_t data;
    if(!read(ADDR_PRESENT_VOLT, &data, 1)) {
      return std::nullopt;
    }
    return data / 10.0f;
  }

  std::optional<uint16_t> AXServo::torque_limit() {
    check_not_broadcast("read the torque");

    uint8_t data[2];
    if(!read(TORQUE_LIMIT, data, 2)) {
      return std::nullopt;
    }
    return data[0] | (data[1] << 8);
  }

  std::optional<uint16_t> AXServo::punch() {
    check_not_broadcast("read the punch");

    uint8_t data[2];
    if(!read(PUNCH, data, 2)) {
      return std::nullopt;
    }
    return data[0] | (data[1] << 8);
  }

  std::optional<uint8_t> AXServo::read_temperature() {
    check_not_broadcast("read the temperature");

    uint8_t data;
    if(!read(ADDR_PRESENT_TEMP, &data, 1)) {
      return std::nullopt;
    }
    return data;
  }

  std::optional<AXServo::Limits> AXServo::angle_limits() {
    check_not_broadcast("read the angle limits");

    // The lower (counter clockwise) limit is held in the CW_ANGLE_LIMIT register, and the upper in the next
    uint8_t data[4];
    if(!read(CW_ANGLE_LIMIT, data, 4)) {
      return std::nullopt;
    }
    float lower = raw_to_degrees(data[0] | (data[1] << 8));
    float upper = raw_to_degrees(data[2] | (data[3] << 8));
    return Limits{ lower, upper };
  }

  std::optional<AXServo::Limits> AXServo::voltage_limits() {
    check_not_broadcast("read the voltage limits");

    uint8_t data[2];
    if(!read(DOWN_LIMIT_VOLTAGE, data, 2)) {
      return std::nullopt;
    }
    return Limits{ data[0] / 10.0f, data[1] / 10.0f };
  }

  std::optional<uint8_t> AXServo::temperature_limit() {
    check_not_broadcast("read the temperature limit");

    uint8_t data;
    if(!read(TEMP_LIMIT, &data, 1)) {
      return std::nullopt;
    }
    return data;
  }

  bool AXServo::set_angle_limits(float lower_degrees, float upper_degrees) {
    uint16_t ccw = 0;
    uint16_t cw = 0;
    if(lower_degrees != upper_degrees) {
      ccw = degrees_to_raw(lower_degrees);
      cw = degrees_to_raw(upper_degrees);
    }

    uint8_t params[] = {
      CW_ANGLE_LIMIT,
      (uint8_t)(ccw & 0xFF), (uint8_t)(ccw >> 8),
      (uint8_t)(cw & 0xFF), (uint8_t)(cw >> 8)
    };
    bool written = write(INST_WRITE, params, 5);
    current_mode = (cw == 0 && ccw == 0) ? MOTOR_MODE : SERVO_MODE;
    return written;
  }

  bool AXServo::set_torque_limit(int torque_limit) {
    uint16_t clamped = std::clamp(torque_limit, 0, 1023);
    uint8_t params[] = { TORQUE_LIMIT, (uint8_t)(clamped & 0xFF), (uint8_t)(clamped >> 8) };
    return write(INST_WRITE, params, 3);
  }

  bool AXServo::set_punch(int punch) {
    uint16_t clamped = std::clamp(punch, 0, 1023);
    uint8_t params[] = { PUNCH, (uint8_t)(clamped & 0xFF), (uint8_t)(clamped >> 8) };
    return write(INST_WRITE, params, 3);
  }

  bool AXServo::set_voltage_limits(float low_v, float high_v) {
    // The registers hold tenths of a volt, from 50 to 160
    uint8_t low_raw = (uint8_t)(std::clamp(low_v, 5.0f, 16.0f) * 10.0f);
    uint8_t high_raw = (uint8_t)(std::clamp(high_v, 5.0f, 16.0f) * 10.0f);
    uint8_t params[] = { DOWN_LIMIT_VOLTAGE, low_raw, high_raw };
    return write(INST_WRITE, params, 3);
  }

  bool AXServo::set_temperature_limit(int limit) {
    uint8_t params[] = { TEMP_LIMIT, (uint8_t)std::clamp(limit, 50, 100) };
    return write(INST_WRITE, params, 2);
  }

  std::optional<AXServo::FaultConfig> AXServo::fault_config() {
    check_not_broadcast("read the fault configuration");

    uint8_t data[2];
    if(!read(ADDR_ALARM_LED, data, 2)) {
      return std::nullopt;
    }
    return FaultConfig{ data[0], data[1] };
  }

  bool AXServo::configure_faults(std::optional<uint8_t> led_bits, std::optional<uint8_t> shutdown_bits) {
    // Read the current settings only for one that is being kept, so a broadcast giving both needs no read
    uint8_t new_led = 0;
    uint8_t new_shutdown = 0;
    if(led_bits && shutdown_bits) {
      new_led = *led_bits;
      new_shutdown = *shutdown_bits;
    }
    else {
      std::optional<FaultConfig> current = fault_config();
      if(!current) {
        logging::warn("[Servo%u] Gave an invalid reply\n", servo_id);
        return false;
      }
      new_led = led_bits.value_or(current->led);
      new_shutdown = shutdown_bits.value_or(current->shutdown);
    }

    uint8_t params[] = { ADDR_ALARM_LED, new_led, new_shutdown };
    return write(INST_WRITE, params, 3);
  }

  bool AXServo::switch_to_servo_mode() {
    bool written = set_angle_limits(-150.0f, 150.0f);
    if(servo_id != BROADCAST_ID) {
      current_mode = SERVO_MODE;
    }
    return written;
  }

  bool AXServo::switch_to_motor_mode() {
    bool written = set_angle_limits(-150.0f, -150.0f);
    if(servo_id != BROADCAST_ID) {
      current_mode = MOTOR_MODE;
    }
    return written;
  }

  void AXServo::check_not_broadcast(const char* action) const {
    if(servo_id == BROADCAST_ID) {
      panic("cannot %s when broadcasting", action);
    }
  }

  bool AXServo::write(uint8_t instruction, const uint8_t* params, uint num_params) {
    // Check if broadcasting, which gets no status reply
    if(servo_id == BROADCAST_ID) {
      send(servo_id, uart, duplexer, instruction, params, num_params);
      return true;
    }
    send_request(servo_id, uart, duplexer, instruction, params, num_params);

    // An invalid status reply is not a failure, since the write was still sent, as in the Python library
    Status status;
    Reply reply = receive(servo_id, true, uart, duplexer, timeout, 0, status);
    if(reply == Reply::NONE) {
      logging::warn("Serial servo #%u did not reply within the expected time\n", servo_id);
      return false;
    }
    if(reply == Reply::VALID && status.error != 0) {
      logging::warn("[Servo%u] Reported error 0x%02x when written to\n", servo_id, status.error);
      return false;
    }
    return true;
  }

  bool AXServo::read(uint8_t address, uint8_t* data, uint num_bytes) {
    uint8_t params[] = { address, (uint8_t)num_bytes };
    send_request(servo_id, uart, duplexer, INST_READ, params, 2);

    Status status;
    if(receive(servo_id, true, uart, duplexer, timeout, num_bytes, status) != Reply::VALID) {
      return false;
    }
    memcpy(data, status.params, num_bytes);
    return true;
  }

  uint16_t AXServo::degrees_to_raw(float degrees) {
    // Round to the nearest 0.5 degrees, then map -150 to 150 onto 0 to 1023. nearbyintf() rounds halves
    // to even, as the Python library's round() does.
    float target_degrees = nearbyintf(degrees * 2.0f) / 2.0f;
    int position = (int)nearbyintf(((target_degrees + 150.0f) / 300.0f) * 1023.0f);
    return std::clamp(position, 0, 1023);
  }

  float AXServo::raw_to_degrees(uint16_t raw) {
    // Round the result to the nearest 0.5 degrees to restore symmetry
    float degrees = ((raw * 300.0f) / 1023.0f) - 150.0f;
    return nearbyintf(degrees * 2.0f) / 2.0f;
  }

  uint16_t AXServo::speed_to_raw(float speed) {
    // Round to the nearest 0.005, then map to 0 to 1023 forwards, or 1024 to 2047 backwards
    float target_speed = nearbyintf(fabsf(speed) * 200.0f) / 200.0f;
    int raw_speed = (int)(target_speed * 1023.0f);
    if(speed >= 0.0f) {
      return std::clamp(raw_speed, 0, 1023);
    }
    return std::clamp(raw_speed + 1024, 1024, 2047);
  }

  float AXServo::raw_to_speed(uint16_t raw) {
    if(raw < 1024) {
      return nearbyintf((raw / 1023.0f) * 200.0f) / 200.0f;
    }
    return -(nearbyintf(((raw - 1024) / 1023.0f) * 200.0f) / 200.0f);
  }

  uint8_t AXServo::checksum(uint8_t id, uint8_t length, uint8_t instruction, const uint8_t* params, uint num_params) {
    // The inverted low byte of the sum of the ID, length, instruction and parameters
    uint sum = id + length + instruction;
    for(uint i = 0; i < num_params; i++) {
      sum += params[i];
    }
    return ~sum & 0xFF;
  }

  uint AXServo::make_packet(uint8_t id, uint8_t instruction, const uint8_t* params, uint num_params, uint8_t* packet) {
    if(num_params > MAX_PARAMS) {
      panic("Too many parameters for one packet. The most is %u", MAX_PARAMS);
    }

    // Build the packet, of two header bytes, the ID, the length, the instruction, its parameters and a
    // checksum. The length counts the instruction, the parameters and the checksum.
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

  void AXServo::send(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, uint8_t instruction, const uint8_t* params, uint num_params) {
    uint8_t packet[MAX_PACKET_SIZE];
    uint size = make_packet(id, instruction, params, num_params, packet);

    duplexer.send_on_data();    // Switch to sending data

    // Clear out the receive FIFO since we are now in send mode
    while(uart_is_readable(uart)) {
      uart_getc(uart);
    }

    uart_write_blocking(uart, packet, size);
  }

  void AXServo::send_request(uint8_t id, uart_inst_t* uart, Duplexer& duplexer, uint8_t instruction, const uint8_t* params, uint num_params) {
    uint8_t packet[MAX_PACKET_SIZE];
    uint size = make_packet(id, instruction, params, num_params, packet);
    duplexer.send_then_receive(uart, packet, size);
  }

  AXServo::Reply AXServo::receive(uint8_t expected_id, bool check_id, uart_inst_t* uart, Duplexer& duplexer, float timeout, uint num_params, Status& status) {
    absolute_time_t end = make_timeout_time_ms((uint32_t)(1000.0f * timeout + 0.5f));

    // Gather bytes until a valid reply is found or the time runs out
    uint8_t buffer[MAX_PACKET_SIZE * 2];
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

      uint used;
      if(find_packet(buffer, count, expected_id, check_id, num_params, status, used)) {
        reply = Reply::VALID;
        break;
      }

      // Drop the bytes that can never be part of a reply
      count -= used;
      memmove(buffer, &buffer[used], count);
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

  bool AXServo::find_packet(const uint8_t* buffer, uint count, uint8_t expected_id, bool check_id, uint num_params, Status& status, uint& used) {
    // A reply is two header bytes, the ID, the length, the error, the parameters and a checksum. The
    // length counts the error, the parameters and the checksum.
    uint expected_length = num_params + 2;

    // Try each place in the buffer that a reply could start, oldest first
    uint start = 0;
    while(start + 3 < count) {
      // Check if a header starts here, followed by an ID and the length of the expected reply. A further
      // 0xFF is still part of the header, since no servo uses it as an ID.
      const uint8_t* packet = &buffer[start];
      if(packet[0] != PACKET_HEADER || packet[1] != PACKET_HEADER || packet[2] == PACKET_HEADER || packet[3] != expected_length) {
        start++;
        continue;
      }

      // Check if the rest of this reply is still to arrive
      uint end = start + expected_length + 4;
      if(end > count) {
        break;
      }

      // Check if the reply is intact and from the expected servo
      if(checksum(packet[2], packet[3], packet[4], &packet[5], num_params) == packet[5 + num_params] &&
         (!check_id || packet[2] == expected_id)) {
        status.id = packet[2];
        status.error = packet[4];
        memcpy(status.params, &packet[5], num_params);
        used = end;
        return true;
      }

      start++;
    }

    used = start;
    return false;
  }


  //--------------------------------------------------
  // AXServoBroadcaster
  //--------------------------------------------------
  AXServoBroadcaster::AXServoBroadcaster(uart_inst_t* uart, Duplexer& duplexer, float timeout)
    : servo(AXServo::BROADCAST_ID, uart, duplexer, timeout) {
  }

  void AXServoBroadcaster::enable_all() {
    servo.enable();
  }

  void AXServoBroadcaster::disable_all() {
    servo.disable();
  }

  void AXServoBroadcaster::move_all_to(float angle, float deg_per_sec) {
    servo.move_to(angle, deg_per_sec);
  }

  void AXServoBroadcaster::queue_move_all(float angle, float deg_per_sec) {
    servo.queue_move(angle, deg_per_sec);
  }

  void AXServoBroadcaster::start_all_queued() {
    servo.start_queued();
  }

  void AXServoBroadcaster::drive_all_at(float speed) {
    servo.drive_at(speed);
  }

  void AXServoBroadcaster::set_all_leds(bool value) {
    servo.set_led(value);
  }

  void AXServoBroadcaster::set_all_angle_limits(float lower, float upper) {
    servo.set_angle_limits(lower, upper);
  }

  void AXServoBroadcaster::set_all_voltage_limits(float lower, float upper) {
    servo.set_voltage_limits(lower, upper);
  }

  void AXServoBroadcaster::set_all_temperature_limits(int upper) {
    servo.set_temperature_limit(upper);
  }

  void AXServoBroadcaster::set_all_punch(int punch) {
    servo.set_punch(punch);
  }

  void AXServoBroadcaster::set_all_torque_limit(int torque) {
    servo.set_torque_limit(torque);
  }

  void AXServoBroadcaster::configure_all_faults(uint8_t led_bits, uint8_t shutdown_bits) {
    servo.configure_faults(led_bits, shutdown_bits);
  }

}
