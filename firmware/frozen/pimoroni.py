import time
from machine import Pin, PWM, ADC


BREAKOUT_GARDEN_I2C_PINS = {"sda": 4, "scl": 5}
PICO_EXPLORER_I2C_PINS = {"sda": 20, "scl": 21}
HEADER_I2C_PINS = {"sda": 20, "scl": 21}

# Motor and encoder directions
NORMAL_DIR = 0x00
REVERSED_DIR = 0x01

BREAKOUT_GARDEN_SPI_SLOT_FRONT = 0
BREAKOUT_GARDEN_SPI_SLOT_BACK = 1
PICO_EXPLORER_SPI_ONBOARD = 2


class Analog:
    def __init__(self, pin, amplifier_gain=1, resistor=0, offset=0):
        self.gain = amplifier_gain
        self.resistor = resistor
        self.offset = offset
        self.pin = ADC(pin)

    def read_voltage(self):
        return max((((self.pin.read_u16() * 3.3) / 65535) + self.offset) / self.gain, 0.0)

    def read_current(self):
        if self.resistor > 0:
            return self.read_voltage() / self.resistor
        else:
            return self.read_voltage()


class AnalogMux:
    def __init__(self, addr0, addr1=None, addr2=None, en=None, muxed_pin=None):
        self.addr0_pin = Pin(addr0, Pin.OUT)
        self.addr1_pin = Pin(addr1, Pin.OUT) if addr1 is not None else None
        self.addr2_pin = Pin(addr2, Pin.OUT) if addr2 is not None else None
        self.en_pin = Pin(en, Pin.OUT) if en is not None else None
        self.max_address = 0b001
        if addr1 is not None:
            self.max_address = 0b011
            if addr2 is not None:
                self.max_address = 0b111
        self.pulls = [None] * (self.max_address + 1)
        self.muxed_pin = muxed_pin

    def select(self, address):
        if address < 0:
            raise ValueError("address is less than zero")
        elif address > self.max_address:
            raise ValueError("address is greater than number of available addresses")
        else:
            if self.muxed_pin and self.pulls[address] is None:
                self.muxed_pin.init(Pin.IN, None)

            self.addr0_pin.value(address & 0b001)

            if self.addr1_pin is not None:
                self.addr1_pin.value(address & 0b010)

            if self.addr2_pin is not None:
                self.addr2_pin.value(address & 0b100)

            if self.en_pin is not None:
                self.en_pin.value(1)

            if self.muxed_pin and self.pulls[address] is not None:
                self.muxed_pin.init(Pin.IN, self.pulls[address])

    def disable(self):
        if self.en_pin is not None:
            self.en_pin.value(0)
        else:
            raise RuntimeError("there is no enable pin assigned to this mux")

    def configure_pull(self, address, pull=None):
        if address < 0:
            raise ValueError("address is less than zero")
        elif address > self.max_address:
            raise ValueError("address is greater than number of available addresses")
        else:
            self.pulls[address] = pull

    def read(self):
        if self.muxed_pin is not None:
            return self.muxed_pin.value()
        else:
            raise RuntimeError("there is no muxed pin assigned to this mux")


class Button:
    def __init__(self, button, invert=True, repeat_time=200, hold_time=1000):
        self.invert = invert
        self.repeat_time = repeat_time
        self.hold_time = hold_time
        self.pin = Pin(button, pull=Pin.PULL_UP if invert else Pin.PULL_DOWN)
        self.last_state = False
        self.pressed = False
        self.pressed_time = 0

    def read(self):
        current_time = time.ticks_ms()
        state = self.raw()
        changed = state != self.last_state
        self.last_state = state

        if changed:
            if state:
                self.pressed_time = current_time
                self.pressed = True
                self.last_time = current_time
                return True
            else:
                self.pressed_time = 0
                self.pressed = False
                self.last_time = 0

        if self.repeat_time == 0:
            return False

        if self.pressed:
            repeat_rate = self.repeat_time
            if self.hold_time > 0 and current_time - self.pressed_time > self.hold_time:
                repeat_rate /= 3
            if current_time - self.last_time > repeat_rate:
                self.last_time = current_time
                return True

        return False

    def raw(self):
        if self.invert:
            return not self.pin.value()
        else:
            return self.pin.value()

    @property
    def is_pressed(self):
        return self.raw()


def rgb_from_hsv(h, s, v):
    if s == 0.0:
        return v, v, v

    sixth = h * 6.0
    i = int(sixth)
    f = sixth - i

    # Each sixth shows the darkest mix and one of the two that travel, never both,
    # so only the shared one is calculated ahead of the branch
    p = v * (1.0 - s)

    i = i % 6
    if i == 0:
        return v, v * (1.0 - s * (1.0 - f)), p
    if i == 1:
        return v * (1.0 - s * f), v, p
    if i == 2:
        return p, v, v * (1.0 - s * (1.0 - f))
    if i == 3:
        return p, v * (1.0 - s * f), v
    if i == 4:
        return v * (1.0 - s * (1.0 - f)), p, v
    return v, p, v * (1.0 - s * f)


class PseudoLED:
    """
    An LED stand-in that stores a brightness without driving a pin. Comms sends
    its brightness it to another board, and PWMLED and DisabledLED build on it.
    """

    # None when the LED is free to light, otherwise the reason it cannot
    in_use_by = None

    def __init__(self):
        self.__brightness = 0

    def brightness(self, brightness):
        self.__brightness = min(1.0, max(0.0, brightness))

    def on(self):
        self.brightness(1)

    def off(self):
        self.brightness(0)

    def toggle(self):
        self.brightness(1 - self.__brightness)


class PWMLED(PseudoLED):
    """
    A basic wrapper for PWM with regular on/off and toggle functions from Pin.
    Intended to be used for driving LEDs with brightness control & compatibility with Pin.
    """

    FREQUENCY = 1000

    def __init__(self, pin, invert=False, gamma=1):
        super().__init__()
        self.__gamma = gamma
        self.__led = PWM(Pin(pin), freq=self.FREQUENCY, duty_u16=0, invert=invert)

    def brightness(self, brightness):
        # Clamped here, not through PseudoLED.brightness, the call costing more than the clamp
        self.__brightness = min(1.0, max(0.0, brightness))
        self.__led.duty_u16(int(pow(self.__brightness, self.__gamma) * 65535 + 0.5))


class DisabledLED(PseudoLED):
    """
    An LED that cannot light, as another pin uses its PWM channel. It drives its pin to the off
    level and prints why on the first attempt to light it, while turning it off passes quietly.
    """

    def __init__(self, pin, invert=False, reason=None):
        super().__init__()
        self.in_use_by = reason if reason is not None else f"GPIO {pin} cannot light, as another pin uses its PWM channel."
        self.__warned = False

        # Drive the pin to its off level, since being left as PWM will make it show the
        # signal of the other GPIO on its channel, or will glow faintly if left floating
        Pin(pin, Pin.OUT, value=invert)

    def brightness(self, brightness):
        if brightness > 0 and not self.__warned:
            print(self.in_use_by)
            self.__warned = True
        super().brightness(brightness)


class ClusterLED(PseudoLED):
    """
    An LED on one channel of a PWMCluster, so more LEDs can light than there are PWM channels.
    The cluster inverts its outputs if made with invert=True, so this class takes no invert.

    Each change rebuilds the cluster's output, which costs more the more channels it has. Made with
    load=False, a change waits for the program to call the cluster's load(), so a program can set
    every LED and then update them together once a frame.
    """

    def __init__(self, cluster, channel, gamma=1, load=True):
        super().__init__()
        self.__cluster = cluster
        self.__channel = channel
        self.__gamma = gamma
        self.__load = load
        cluster.duty(channel, 0, load=load)

    def brightness(self, brightness):
        # Clamped here, not through PseudoLED.brightness, the call costing more than the clamp
        self.__brightness = min(1.0, max(0.0, brightness))
        self.__cluster.duty(self.__channel, pow(self.__brightness, self.__gamma), load=self.__load)


class RGBLED:
    """Three LEDs driven together as red, green and blue, each from a pin or any PseudoLED."""

    def __init__(self, r, g, b, invert=True, gamma=1):
        self.led_r = r if isinstance(r, PseudoLED) else PWMLED(r, invert=invert, gamma=gamma)
        self.led_g = g if isinstance(g, PseudoLED) else PWMLED(g, invert=invert, gamma=gamma)
        self.led_b = b if isinstance(b, PseudoLED) else PWMLED(b, invert=invert, gamma=gamma)

        # The same three as a sequence, so they can be indexed and iterated
        self.leds = (self.led_r, self.led_g, self.led_b)

    def __rgb(self, r, g, b):
        self.led_r.brightness(r)
        self.led_g.brightness(g)
        self.led_b.brightness(b)

    def set_rgb(self, r, g, b):
        self.__rgb(r / 255, g / 255, b / 255)

    def set_hsv(self, h, s, v):
        self.__rgb(*rgb_from_hsv(h, s, v))

    # White, the colour every channel at full makes
    def on(self):
        self.__rgb(1, 1, 1)

    def off(self):
        self.__rgb(0, 0, 0)


# A simple class for handling Proportional, Integral & Derivative (PID) control calculations
class PID:
    def __init__(self, kp, ki, kd, sample_rate):
        self.kp = kp
        self.ki = ki
        self.kd = kd
        self.setpoint = 0
        self._error_sum = 0
        self._last_value = 0
        self._sample_rate = sample_rate

    def calculate(self, value, value_change=None):
        error = self.setpoint - value
        self._error_sum += error * self._sample_rate
        if value_change is None:
            rate_error = (value - self._last_value) / self._sample_rate
        else:
            rate_error = value_change
        self._last_value = value

        return (error * self.kp) + (self._error_sum * self.ki) - (rate_error * self.kd)


class Buzzer:
    def __init__(self, pin):
        self.pwm = PWM(Pin(pin))

    def set_tone(self, freq, duty=0.5):
        if freq < 50.0:  # uh... https://github.com/micropython/micropython/blob/af64c2ddbd758ab6bac0fcca94c66d89046663be/ports/rp2/machine_pwm.c#L105-L119
            self.pwm.duty_u16(0)
            return False

        self.pwm.freq(freq)
        self.pwm.duty_u16(int(65535 * duty))
        return True


class ShiftRegister:
    def __init__(self, clk, lat, dat):
        self.clk = Pin(clk, Pin.OUT)
        self.lat = Pin(lat, Pin.OUT)
        self.dat = Pin(dat, Pin.IN)

    def __iter__(self):
        self.lat.off()
        self.lat.on()
        for _ in range(8):
            yield self.dat.value()
            self.clk.on()
            self.clk.off()

    def __getitem__(self, k):
        return list(self)[k]

    def read(self):
        out = 0
        for bit in self:
            out <<= 1
            out += bit
        return out

    def is_set(self, mask):
        return self.read() & mask == mask
