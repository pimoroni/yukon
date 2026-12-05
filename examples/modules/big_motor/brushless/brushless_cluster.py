import math
from pimoroni_yukon import Yukon
from pimoroni_yukon import SLOT1 as SLOT_U
from pimoroni_yukon import SLOT2 as SLOT_V
from pimoroni_yukon import SLOT3 as SLOT_W
from pimoroni_yukon.modules import BigMotorModule
from pimoroni_yukon.timing import ticks_ms, ticks_add
from brushless import BrushlessCluster

"""
Turn a brushless motor from three Big Motor + Encoder Modules connected to Slots 1, 2 and 3, using a BrushlessCluster.
Each of the motor's three wires goes to the + terminal of one module, with the - terminals unused.
The motor is turned at a steady speed, without any feedback of where its shaft is.

The brushless module is experimental, so its functions may change in future releases.

Press "Boot/User" to exit the program.
"""

# Constants
SPEED = 2.0             # How many electrical revolutions to turn through each second. The shaft turns once for every pole pair
DRIVE = 0.05            # How far each phase swings either side of half power. Start low and raise it until the motor turns reliably
UPDATES = 100           # How many times to update the motor per second
FREQUENCY = 25000       # The PWM frequency to drive the motor at
CLUSTER_PIO = 0         # The PIO system to use (0 or 1) to drive the brushless cluster
CLUSTER_SM = 0          # The State Machine (SM) to use to drive the brushless cluster
MOTOR = 0               # The motor's index within the cluster

# Variables
yukon = Yukon()                                                     # Create a new Yukon object
u_module = BigMotorModule(init_motor=False, init_encoder=False)     # Create a BigMotorModule object for the motor's U phase
v_module = BigMotorModule(init_motor=False, init_encoder=False)     # Create a BigMotorModule object for the motor's V phase
w_module = BigMotorModule(init_motor=False, init_encoder=False)     # Create a BigMotorModule object for the motor's W phase
angle = 0                                                           # The electrical angle to drive the motor to

# Wrap the code in a try block, to catch any exceptions (including KeyboardInterrupt)
try:
    # Register the BigMotorModule objects with their respective slots
    yukon.register_with_slot(u_module, SLOT_U)
    yukon.register_with_slot(v_module, SLOT_V)
    yukon.register_with_slot(w_module, SLOT_W)

    # Verify that the BigMotorModules are attached to Yukon, and initialise them
    yukon.verify_and_initialise()

    # Create a BrushlessCluster with one motor, giving it each module's pair of motor pins as one phase of that motor
    motors = BrushlessCluster(CLUSTER_PIO, CLUSTER_SM,
                              [(u_module.motor_pins, v_module.motor_pins, w_module.motor_pins)],
                              freq=FREQUENCY)

    yukon.enable_main_output()      # Turn on power to the module slots

    # Enable the motor driver on each BigMotorModule
    u_module.enable()
    v_module.enable()
    w_module.enable()

    motors.enable_all()             # Enable the brushless motor's outputs

    current_time = ticks_ms()       # Record the start time of the program loop

    # Loop until the BOOT/USER button is pressed
    while not yukon.is_boot_pressed():

        # Set each phase to a point on a sine wave, a third of a revolution apart from the others
        motors.duties(MOTOR,
                      0.5 + DRIVE * math.sin(angle),
                      0.5 + DRIVE * math.sin(angle - math.pi * 2 / 3),
                      0.5 + DRIVE * math.sin(angle + math.pi * 2 / 3))

        # Advance the angle, wrapping it after each full revolution
        angle = (angle + math.pi * 2 * SPEED / UPDATES) % (math.pi * 2)

        # Advance the current time by a number of seconds
        current_time = ticks_add(current_time, int(1000 / UPDATES))

        # Monitor sensors until the current time is reached, recording the min, max, and average for each
        # This approach accounts for the updates taking a non-zero amount of time to complete
        yukon.monitor_until_ms(current_time)

finally:
    # Put the board back into a safe state, regardless of how the program may have ended
    yukon.reset()
