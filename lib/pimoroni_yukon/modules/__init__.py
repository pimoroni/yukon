# SPDX-FileCopyrightText: 2025 Christopher Parrott for Pimoroni Ltd
#
# SPDX-License-Identifier: MIT

from pimoroni_yukon.modules import signatures

# Each module class, the file it lives in and the reading that identifies it. Order matters
# because the first signature to match wins. Holding all three here lets a slot be identified
# without importing anything, so only the class that matched is loaded into memory.
KNOWN_MODULES = (
    ("AudioAmpModule",        "audio_amp",         signatures.AUDIO_AMP),
    ("BenchPowerModule",      "bench_power",       signatures.BENCH_POWER),
    ("BigMotorModule",        "big_motor",         signatures.BIG_MOTOR),
    ("DualMotorModule",       "dual_motor",        signatures.DUAL_MOTOR),
    ("DualOutputModule",      "dual_output",       signatures.DUAL_OUTPUT),
    ("LEDStripModule",        "led_strip",         signatures.LED_STRIP),
    ("MechKeyModule",         "mech_key",          signatures.MECH_KEY),
    ("MicroSDModule",         "micro_sd",          signatures.MICRO_SD),
    ("PotModule",             "potentiometer",     signatures.POTENTIOMETER),
    ("ProtoPotModule",        "proto",             signatures.PROTO_POT),
    ("QuadServoDirectModule", "quad_servo_direct", signatures.QUAD_SERVO_DIRECT),
    ("QuadServoRegModule",    "quad_servo_reg",    signatures.QUAD_SERVO_REG),
    ("RM2WirelessModule",     "rm2_wireless",      signatures.RM2_WIRELESS),
    ("SerialServoModule",     "serial_servo",      signatures.SERIAL_SERVO),
)


# Import the file holding 'name' and bind the class here, so a later read costs nothing
def __load(name):
    for known, source, _ in KNOWN_MODULES:
        if known == name:
            break
    else:
        raise AttributeError(name)

    # A class added by add_known_module() has no file here, and was bound when it was added
    if source is None:
        return globals()[name]

    value = getattr(__import__(__name__ + "." + source, None, None, (name,)), name)
    globals()[name] = value
    return value


def is_known(module_type):
    """ Whether module_type is one of the module classes listed here.

    Checked by name, so registering a module does not import the other ten. The identity test
    then rejects a different class that happens to share a name.
    """
    name = module_type.__name__
    for known, _, _ in KNOWN_MODULES:
        if known == name:
            return module_type is __load(name)
    return False


def add_known_module(module_type, first=False):
    """ Let Yukon detect a module class from outside the library, by the SIGNATURE it carries.

    A SIGNATURE sharing an address with a known module is refused, unless first is True, which puts
    the class ahead of the others so it wins that address. The addition lasts until the board
    resets, so a program makes it each time.
    """
    global KNOWN_MODULES
    from pimoroni_yukon.modules.common import YukonModule

    if not issubclass(module_type, YukonModule):
        raise TypeError(f"{module_type} is not a Yukon module class")
    if module_type.SIGNATURE is None:
        raise ValueError(f"{module_type.__name__} has no SIGNATURE for Yukon to detect it by")

    name = module_type.__name__
    for known, _, signature in KNOWN_MODULES:
        if known == name:
            raise ValueError(f"a module named {name} is already known")
        if not first and signatures.overlaps(module_type.SIGNATURE, signature):
            raise ValueError(f"{name} shares an address with {known}. Give it a different SIGNATURE, or add it with `first=True` to have it detected instead of {known}")

    globals()[name] = module_type
    row = (name, None, module_type.SIGNATURE)
    KNOWN_MODULES = (row,) + KNOWN_MODULES if first else KNOWN_MODULES + (row,)


def match(adc1_level, adc2_level, slow1, slow2, slow3):
    """ The module class a slot's reading identifies, or None. Only the match is imported. """
    for name, _, signature in KNOWN_MODULES:
        if signatures.matches(signature, adc1_level, adc2_level, slow1, slow2, slow3):
            return __load(name)
    return None


def __getattr__(name):
    return __load(name)
