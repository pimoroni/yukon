// SPDX-FileCopyrightText: 2026 Christopher Parrott for Pimoroni Ltd
//
// SPDX-License-Identifier: MIT

#include "handlers.hpp"

#include <cstdio>

using namespace pimoroni;

namespace yukon_control {

  static constexpr float SERVO_MIN_DEGREES = -90.0f;
  static constexpr float SERVO_MAX_DEGREES = 90.0f;
  // Big Motor encoders use PIO0 alone, as the UART holds PIO1. Its four state machines cover the four
  // Big Motors a Yukon can have before their PWM pins clash.
  static constexpr unsigned ENCODER_PIO = 0;
  static constexpr unsigned ENCODER_STATE_MACHINES = 4;

  struct TypeName {
    const ModuleType* type;
    const char* name;
  };

  // The modules Pimoroni sells, so detect names those that reg does not yet accept. Any other type
  // detection matches, such as the Proto Potentiometer built as an example, reads as unknown.
  static const TypeName TYPE_NAMES[] = {
    {&AudioAmpModule::TYPE, "audio_amp"},
    {&BenchPowerModule::TYPE, "bench_power"},
    {&BigMotorModule::TYPE, "big_motor"},
    {&DualMotorModule::TYPE, "dual_motor"},
    {&DualOutputModule::TYPE, "dual_output"},
    {&LEDStripModule::TYPE, "led_strip"},
    {&MechKeyModule::TYPE, "mech_key"},
    {&MicroSDModule::TYPE, "micro_sd"},
    {&PotModule::TYPE, "pot"},
    {&QuadServoDirectModule::TYPE, "quad_servo_direct"},
    {&QuadServoRegModule::TYPE, "quad_servo_reg"},
    {&RM2WirelessModule::TYPE, "rm2_wireless"},
    {&SerialServoModule::TYPE, "serial_servo"},
  };

  void Value::write(char* text, size_t size) const {
    if(kind == DECIMAL) {
      snprintf(text, size, "%s", FloatRepr(decimal).c_str());
    }
    else {
      snprintf(text, size, "%ld", (long)whole);
    }
  }

  const char* type_name(const ModuleType* type) {
    if(type == nullptr) {
      return "none";
    }
    for(const TypeName& entry : TYPE_NAMES) {
      if(entry.type == type) {
        return entry.name;
      }
    }
    return "unknown";
  }

  // Read a positive number option into value
  static Status positive_option(const Word& text, float& value) {
    if(!parse_number(text, value) || value <= 0.0f) {
      return bad_argument("option needs a positive number");
    }
    return Status{};
  }

  // Read a 0 or 1 option into value
  static Status bool_option(const Word& text, bool& value) {
    if(!parse_bool(text, value)) {
      return bad_argument("option needs 0 or 1");
    }
    return Status{};
  }

  Status parse_config(const Word& type, const Word* options, size_t option_count, ModuleConfig& config) {
    config = ModuleConfig{};
    if(type.is("big_motor")) config.type = ModuleConfig::BIG_MOTOR;
    else if(type.is("dual_motor")) config.type = ModuleConfig::DUAL_MOTOR;
    else if(type.is("quad_servo_direct")) config.type = ModuleConfig::QUAD_SERVO_DIRECT;
    else if(type.is("quad_servo_reg")) config.type = ModuleConfig::QUAD_SERVO_REG;
    else if(type.is("dual_output")) config.type = ModuleConfig::DUAL_OUTPUT;
    else if(type.is("bench_power")) config.type = ModuleConfig::BENCH_POWER;
    else {
      return bad_argument("unknown or unsupported module type");
    }

    for(size_t i = 0; i < option_count; i++) {
      Word name, value;
      if(!split_option(options[i], name, value)) {
        return bad_argument("options are written name=value");
      }

      Status status = bad_argument("unknown option for this module type");
      bool is_motor = (config.type == ModuleConfig::BIG_MOTOR || config.type == ModuleConfig::DUAL_MOTOR);
      bool has_pgood = (config.type == ModuleConfig::QUAD_SERVO_REG || config.type == ModuleConfig::DUAL_OUTPUT ||
                        config.type == ModuleConfig::BENCH_POWER);

      if(is_motor && name.is("freq")) {
        status = positive_option(value, config.frequency);
      }
      else if(config.type == ModuleConfig::BIG_MOTOR && name.is("cpr")) {
        status = positive_option(value, config.counts_per_rev);
      }
      else if(config.type == ModuleConfig::BIG_MOTOR && name.is("encoder")) {
        status = bool_option(value, config.encoder);
      }
      else if(config.type == ModuleConfig::BIG_MOTOR && name.is("direction")) {
        status = bool_option(value, config.reversed);
      }
      else if(config.type == ModuleConfig::DUAL_MOTOR && name.is("current_limit")) {
        status = positive_option(value, config.current_limit);
        if(status.ok() && (config.current_limit < DualMotorModule::MIN_CURRENT_LIMIT ||
                           config.current_limit > DualMotorModule::MAX_CURRENT_LIMIT)) {
          status = bad_argument("current_limit is outside the module's range");
        }
      }
      else if(has_pgood && name.is("halt_on_not_pgood")) {
        status = bool_option(value, config.halt_on_not_pgood);
      }

      if(!status.ok()) {
        return status;
      }
    }
    return Status{};
  }

  Status ModuleHandler::enable(bool, bool) { return bad_slot("module has no enable"); }
  Status ModuleHandler::motor(unsigned, MotorAction, float, bool) { return bad_slot("module has no motors"); }
  Status ModuleHandler::servo(unsigned, bool, float, bool) { return bad_slot("module has no servos"); }
  Status ModuleHandler::output(unsigned, bool, bool) { return bad_slot("module has no switched outputs"); }
  Status ModuleHandler::voltage(float, bool) { return bad_slot("module has no voltage setting"); }
  Status ModuleHandler::read(const Word&, unsigned, Value&) { return bad_argument("module has no such reading"); }
  Status ModuleHandler::get_setting(const Word&, Value&) { return bad_argument("module has no such setting"); }
  Status ModuleHandler::set_setting(const Word&, float, bool) { return bad_argument("module has no such setting"); }

  // Check a channel against a module's count of them. A module with one channel also takes none.
  static Status check_channel(unsigned channel, unsigned count) {
    if(channel == 0 && count > 1) {
      return bad_slot("give a channel, such as 3.2");
    }
    if(channel > count) {
      return bad_slot("no such channel");
    }
    return Status{};
  }

  // Carry out a motor action on a motor
  static void act_on_motor(motor::Motor& target, MotorAction action, float speed) {
    switch(action) {
      case MotorAction::SPEED: target.speed(speed); break;
      case MotorAction::STOP: target.stop(); break;
      case MotorAction::COAST: target.coast(); break;
      case MotorAction::BRAKE: target.brake(); break;
    }
  }

  // Check a motor speed is within the motor library's default scale
  static Status check_speed(MotorAction action, float speed) {
    if(action == MotorAction::SPEED && (speed < -1.0f || speed > 1.0f)) {
      return bad_argument("speed is outside -1 to 1");
    }
    return Status{};
  }


  /***** Big Motor + Encoder *****/

  class BigMotorHandler : public ModuleHandler {
  private:
    BigMotorModule big_motor;
    bool reversed;
    bool has_encoder;

  public:
    BigMotorHandler(const ModuleConfig& config, unsigned encoder_index)
      : big_motor(config.frequency > 0.0f ? config.frequency : BigMotorModule::DEFAULT_FREQUENCY,
                  ENCODER_PIO, encoder_index % ENCODER_STATE_MACHINES,
                  config.counts_per_rev > 0.0f ? config.counts_per_rev : BigMotorModule::DEFAULT_COUNTS_PER_REV,
                  true, config.encoder),
        reversed(config.reversed), has_encoder(config.encoder) {}

    YukonModule& module() override { return big_motor; }

    void initialised() override {
      if(has_encoder && reversed) {
        big_motor.encoder().direction(REVERSED_DIR);
      }
    }

    void stop() override {
      big_motor.motor().stop();
      big_motor.disable();
    }

    Status enable(bool on, bool apply) override {
      if(apply) {
        on ? big_motor.enable() : big_motor.disable();
      }
      return Status{};
    }

    Status motor(unsigned channel, MotorAction action, float speed, bool apply) override {
      Status status = check_channel(channel, BigMotorModule::NUM_MOTORS);
      if(status.ok()) status = check_speed(action, speed);
      if(status.ok() && apply) {
        act_on_motor(big_motor.motor(), action, speed);
      }
      return status;
    }

    Status read(const Word& name, unsigned channel, Value& value) override {
      if(channel > 1) {
        return bad_slot("no such channel");
      }
      if(name.is("enc")) {
        if(!has_encoder) {
          return bad_argument("module was registered without its encoder");
        }
        value = Value::of_whole(big_motor.encoder().count());
      }
      else if(name.is("cur")) value = Value::of_float(big_motor.read_current());
      else if(name.is("temp")) value = Value::of_float(big_motor.read_temperature());
      else if(name.is("fault")) value = Value::of_bool(big_motor.read_fault());
      else if(name.is("speed")) value = Value::of_float(big_motor.motor().speed());
      else {
        return ModuleHandler::read(name, channel, value);
      }
      return Status{};
    }
  };


  /***** Dual Motor *****/

  class DualMotorHandler : public ModuleHandler {
  private:
    DualMotorModule dual_motor;

  public:
    explicit DualMotorHandler(const ModuleConfig& config)
      : dual_motor(config.frequency > 0.0f ? config.frequency : DualMotorModule::DEFAULT_FREQUENCY,
                   config.current_limit > 0.0f ? config.current_limit : DualMotorModule::DEFAULT_CURRENT_LIMIT) {}

    YukonModule& module() override { return dual_motor; }

    void stop() override {
      for(unsigned i = 0; i < DualMotorModule::NUM_MOTORS; i++) {
        dual_motor.motors(i).stop();
      }
      dual_motor.disable();
    }

    Status enable(bool on, bool apply) override {
      if(apply) {
        on ? dual_motor.enable() : dual_motor.disable();
      }
      return Status{};
    }

    Status motor(unsigned channel, MotorAction action, float speed, bool apply) override {
      Status status = check_channel(channel, DualMotorModule::NUM_MOTORS);
      if(status.ok()) status = check_speed(action, speed);
      if(status.ok() && apply) {
        act_on_motor(dual_motor.motors(channel - 1), action, speed);
      }
      return status;
    }

    Status read(const Word& name, unsigned channel, Value& value) override {
      if(name.is("speed")) {
        Status status = check_channel(channel, DualMotorModule::NUM_MOTORS);
        if(status.ok()) value = Value::of_float(dual_motor.motors(channel - 1).speed());
        return status;
      }
      if(channel != 0) return bad_slot("this reading takes no channel");
      if(name.is("temp")) value = Value::of_float(dual_motor.read_temperature());
      else if(name.is("fault")) value = Value::of_bool(dual_motor.read_fault());
      else {
        return ModuleHandler::read(name, channel, value);
      }
      return Status{};
    }

    Status get_setting(const Word& name, Value& value) override {
      if(name.is("current_limit")) {
        value = Value::of_float(dual_motor.current_limit());
        return Status{};
      }
      return ModuleHandler::get_setting(name, value);
    }

    Status set_setting(const Word& name, float value, bool apply) override {
      if(name.is("current_limit")) {
        if(value < DualMotorModule::MIN_CURRENT_LIMIT || value > DualMotorModule::MAX_CURRENT_LIMIT) {
          return bad_argument("current_limit is outside the module's range");
        }
        if(apply) {
          dual_motor.set_current_limit(value);
        }
        return Status{};
      }
      return ModuleHandler::set_setting(name, value, apply);
    }
  };


  /***** Quad Servo Direct and Quad Servo Regulated *****/

  // The servo commands both quad servo modules share, for a module class with servos(index)
  template<class Module>
  class QuadServoHandler : public ModuleHandler {
  protected:
    Module quad_servo;

    Status servo_command(unsigned channel, bool off, float degrees, bool apply) {
      Status status = check_channel(channel, Module::NUM_SERVOS);
      if(status.ok() && !off && (degrees < SERVO_MIN_DEGREES || degrees > SERVO_MAX_DEGREES)) {
        status = bad_argument("servo value is outside -90 to 90");
      }
      if(status.ok() && apply) {
        off ? quad_servo.servos(channel - 1).disable() : quad_servo.servos(channel - 1).value(degrees);
      }
      return status;
    }

    void disable_servos() {
      for(unsigned i = 0; i < Module::NUM_SERVOS; i++) {
        quad_servo.servos(i).disable();
      }
    }

  public:
    template<typename... Args>
    explicit QuadServoHandler(Args... args) : quad_servo(args...) {}

    YukonModule& module() override { return quad_servo; }

    Status servo(unsigned channel, bool off, float degrees, bool apply) override {
      return servo_command(channel, off, degrees, apply);
    }

    Status read(const Word& name, unsigned channel, Value& value) override {
      if(name.is("servo")) {
        Status status = check_channel(channel, Module::NUM_SERVOS);
        if(status.ok()) value = Value::of_float(quad_servo.servos(channel - 1).value());
        return status;
      }
      return ModuleHandler::read(name, channel, value);
    }
  };

  class QuadServoDirectHandler : public QuadServoHandler<QuadServoDirectModule> {
  public:
    QuadServoDirectHandler() : QuadServoHandler(true) {}

    void stop() override {
      disable_servos();
    }
  };

  class QuadServoRegHandler : public QuadServoHandler<QuadServoRegModule> {
  public:
    explicit QuadServoRegHandler(const ModuleConfig& config) : QuadServoHandler(true, config.halt_on_not_pgood) {}

    void stop() override {
      disable_servos();
      quad_servo.disable();
    }

    Status enable(bool on, bool apply) override {
      if(apply) {
        on ? quad_servo.enable() : quad_servo.disable();
      }
      return Status{};
    }

    Status read(const Word& name, unsigned channel, Value& value) override {
      if(name.is("servo")) return QuadServoHandler::read(name, channel, value);
      if(channel != 0) return bad_slot("this reading takes no channel");
      if(name.is("temp")) value = Value::of_float(quad_servo.read_temperature());
      else if(name.is("pgood")) value = Value::of_bool(quad_servo.read_power_good());
      else {
        return ModuleHandler::read(name, channel, value);
      }
      return Status{};
    }
  };


  /***** Dual Switched Output *****/

  class DualOutputHandler : public ModuleHandler {
  private:
    DualOutputModule dual_output;

  public:
    explicit DualOutputHandler(const ModuleConfig& config) : dual_output(config.halt_on_not_pgood) {}

    YukonModule& module() override { return dual_output; }

    void stop() override {
      dual_output.disable();
    }

    Status output(unsigned channel, bool on, bool apply) override {
      Status status = check_channel(channel, DualOutputModule::NUM_OUTPUTS);
      if(status.ok() && apply) {
        on ? dual_output.enable(channel - 1) : dual_output.disable(channel - 1);
      }
      return status;
    }

    Status read(const Word& name, unsigned channel, Value& value) override {
      if(channel != 0) return bad_slot("this reading takes no channel");
      if(name.is("temp")) value = Value::of_float(dual_output.read_temperature());
      else if(name.is("pgood")) value = Value::of_bool(dual_output.read_power_good1());
      else if(name.is("pgood2")) value = Value::of_bool(dual_output.read_power_good2());
      else {
        return ModuleHandler::read(name, channel, value);
      }
      return Status{};
    }
  };


  /***** Bench Power *****/

  class BenchPowerHandler : public ModuleHandler {
  private:
    BenchPowerModule bench_power;

  public:
    explicit BenchPowerHandler(const ModuleConfig& config) : bench_power(config.halt_on_not_pgood) {}

    YukonModule& module() override { return bench_power; }

    void stop() override {
      bench_power.disable();
    }

    Status enable(bool on, bool apply) override {
      if(apply) {
        on ? bench_power.enable() : bench_power.disable();
      }
      return Status{};
    }

    Status voltage(float volts, bool apply) override {
      if(volts < 0.0f || volts > BenchPowerModule::VOLTAGE_AT_PWM_MAX) {
        return bad_argument("voltage is outside the module's range");
      }
      if(apply) {
        bench_power.set_voltage(volts);
      }
      return Status{};
    }

    Status read(const Word& name, unsigned channel, Value& value) override {
      if(channel != 0) return bad_slot("this reading takes no channel");
      if(name.is("temp")) value = Value::of_float(bench_power.read_temperature());
      else if(name.is("pgood")) value = Value::of_bool(bench_power.read_power_good());
      else if(name.is("v")) value = Value::of_float(bench_power.read_voltage());
      else {
        return ModuleHandler::read(name, channel, value);
      }
      return Status{};
    }
  };


  ModuleHandler* create_handler(const ModuleConfig& config, unsigned encoder_index) {
    switch(config.type) {
      case ModuleConfig::BIG_MOTOR: return new BigMotorHandler(config, encoder_index);
      case ModuleConfig::DUAL_MOTOR: return new DualMotorHandler(config);
      case ModuleConfig::QUAD_SERVO_DIRECT: return new QuadServoDirectHandler();
      case ModuleConfig::QUAD_SERVO_REG: return new QuadServoRegHandler(config);
      case ModuleConfig::DUAL_OUTPUT: return new DualOutputHandler(config);
      case ModuleConfig::BENCH_POWER: return new BenchPowerHandler(config);
      default: return nullptr;
    }
  }

}
