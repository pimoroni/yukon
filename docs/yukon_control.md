# Yukon Control - Protocol Reference (Experimental) <!-- omit in toc -->

The Yukon Control firmware turns Yukon into a peripheral for another computer. A Raspberry Pi, a PC or anything else with a serial port sends Yukon one text command per line, and Yukon replies with one line per command. Your program on the computer makes the decisions, and Yukon drives the modules.

Yukon keeps its own protections running throughout. It monitors its voltages, current and temperature, and stops everything if your program stops talking to it, so a crash or an unplugged cable does not leave motors running.

**:warning: This firmware is experimental. Its commands and replies may change in a later release.**

- [Getting Started](#getting-started)
  - [Installing the Firmware](#installing-the-firmware)
  - [Connecting over USB](#connecting-over-usb)
  - [Connecting over UART](#connecting-over-uart)
  - [A First Session](#a-first-session)
- [Lines](#lines)
- [Values and Addresses](#values-and-addresses)
- [Replies, Events and Streams](#replies-events-and-streams)
- [Session States](#session-states)
- [Commands](#commands)
  - [Session](#session)
  - [Modules](#modules)
  - [Power](#power)
  - [Driving](#driving)
  - [Reading](#reading)
  - [Settings](#settings)
  - [Batches](#batches)
- [Failsafe and Faults](#failsafe-and-faults)
- [Errors](#errors)
- [Versions](#versions)


## Getting Started

### Installing the Firmware

The Yukon Control firmware is built with the [Yukon C++ Library](/cpp/README.md), and each of [Yukon's releases](https://github.com/pimoroni/yukon/releases) has it as a file ending in `-yukon-control.uf2`. Install it as you would any Yukon firmware: hold the BOOT/USER button while connecting Yukon to your computer, then copy the file to the drive that appears.

To return to MicroPython, put Yukon back into bootloader mode the same way and copy a MicroPython firmware to it. The Yukon Control firmware never uses more flash than MicroPython's firmware does, so files you saved under MicroPython, and anything in its `/rom` partition, are still there afterwards, provided you copy the MicroPython firmware without `with-filesystem` in its name. That version replaces the files with a fresh copy of the library.

The Yukon Control firmware currently supports these modules:

* Big Motor + Encoder
* Dual Motor
* Dual Switched Output
* Bench Power
* Quad Servo Direct
* Quad Servo Regulated

`detect` names any other module it finds, but it cannot yet be registered.


### Connecting over USB

Over USB, Yukon appears as two serial ports. One carries the protocol, and the other carries log messages, such as the module checks Yukon prints when it initialises. To find the protocol port, send `?` to each port and use the one that replies with `ok yukon-control`.

Yukon only sends replies while a program has the protocol port open, with DTR set, as serial libraries such as `pyserial` do by default. The baud rate setting is ignored over USB.

:information_source: The Yukon Control firmware uses the same USB ID as Yukon's MicroPython firmware, so tools such as Thonny and `mpremote` may offer to connect to it. They cannot talk to it, so use your own program or a serial terminal instead.


### Connecting over UART

Yukon also listens on a UART on its expansion header, at 115200 baud, 8 data bits, no parity and 1 stop bit. It is always on, so there is nothing to set up.

| Yukon expansion header | Raspberry Pi GPIO header |
|---|---|
| GP26 (Yukon transmits) | GPIO 15, RXD, pin 10 |
| GP27 (Yukon receives) | GPIO 14, TXD, pin 8 |
| GND | GND, such as pin 6 |

The UART works at 3.3V, matching the Raspberry Pi, so the two connect directly.

:warning: **Do not connect GP26 or GP27 to 5V logic.**

On a Raspberry Pi, turn on the serial port and turn off the serial login shell with `raspi-config`, under Interface Options, then use `/dev/serial0`.

Both USB and the UART can be used at the same time. Each reply goes back the way its command came. Events and stream samples go to whichever connection sent the most recent line.


### A First Session

This session drives two Big Motors, in Slots 2 and 3, whose encoders count backwards relative to their motors. `>` marks what your program sends and `<` what Yukon replies.

```
> ?
< ok yukon-control 1.0 0.1.0
> detect
< ok 1 none 2 big_motor 3 big_motor 4 none 5 none 6 none
> reg 2 big_motor cpr=360 direction=1
< ok
> reg 3 big_motor cpr=360 direction=1
< ok
> init
< ok
> fs 250
< ok
> on
< ok
> en 2 1; en 3 1
< ok
> stream 20 2.enc 3.enc vin
< ok
< st 10512 0 0 12.1
> m 2 0.5; m 3 -0.5
< ok
< st 10562 41 -40 12.0
> off
< ok
```

Any serial terminal can send these by hand, which is a good way to try the commands before writing a program. For Python programs to start from, see the [Yukon Control examples](/control/README.md).


## Lines

* A line is printable ASCII, ending with a line feed. Yukon ignores carriage returns, so CRLF endings work too.
* A line can be up to 256 characters long, not counting its ending.
* Words are separated by spaces. Commands and keywords are lower case.
* Several commands can share a line, separated by `;`. See [Batches](#batches).
* A blank line is ignored and gets no reply.
* Yukon does not echo what it receives.

A line can end with a checksum, which is `*` followed by a number from 0 to 255. The number is the bitwise XOR of every byte before the `*`. A line with a correct checksum gets a reply with a checksum of its own, and a line with a wrong one gets `err Checksum`. Lines without a checksum are accepted as they are. This follows the ODrive ASCII protocol.


## Values and Addresses

| Kind | Form | Notes |
|---|---|---|
| Number | Decimal, with an optional sign and fraction, such as `-0.25` | Yukon writes numbers the way Python does, such as `12.0` |
| Boolean | `0` or `1` | |
| Slot | `1` to `6` | As printed on Yukon |
| Channel | `slot.channel`, such as `3.2` | Channels count from 1, so `3.2` is the second motor of a Dual Motor module in Slot 3. A module with one channel, such as Big Motor, takes the slot alone |
| Motor speed | `-1` to `1` | |
| Servo value | `-90` to `90` | In degrees |
| Voltage, current, temperature | Volts, amps, degrees Celsius | |
| Encoder position | Counts | Divide by the counts per revolution to get revolutions |


## Replies, Events and Streams

Every line your program sends gets exactly one reply line, in order:

| Reply | Meaning |
|---|---|
| `ok` | The line was carried out |
| `ok <values>` | The line was carried out, and these are its results, separated by spaces |
| `err <name> <text>` | The line was not carried out. See [Errors](#errors) |

Yukon also sends two kinds of line without being asked. Your program tells them apart from replies by their first word.

| Line | Meaning |
|---|---|
| `ev <event> <details>` | Something happened: `ev fault`, `ev failsafe`, `ev boot` or `ev disconnect`. See [Failsafe and Faults](#failsafe-and-faults) |
| `st <ms> <values>` | One sample of a stream, with Yukon's time in milliseconds since it started |

These can arrive between a command and its reply, so read lines until the reply arrives, and handle the others as they come.


## Session States

| State | Reached by | Allows |
|---|---|---|
| `idle` | Power-up, `reset`, or an error from `init` | `?`, `ping`, `state`, `detect`, `reg`, `unreg`, `init`, `led`, `fs`, `baud`, and reading the board |
| `ready` | `init` | Everything in `idle` except `reg`, `unreg` and `init`, plus `on`, settings and reading modules |
| `running` | `on` | Everything, including driving motors, servos and outputs |

`off`, a fault, the failsafe or the BOOT/USER button return Yukon from `running` to `ready`. A command Yukon cannot accept in its current state gets `err NotReady`. To change which modules are registered, send `reset` and register them again.


## Commands

Square brackets mark optional parts.

### Session

| Command | Reply | Does |
|---|---|---|
| `?` | `ok yukon-control <protocol> <firmware>` | Identifies the firmware. See [Versions](#versions) |
| `ping` | `ok` | Nothing, apart from resetting the failsafe timer |
| `state` | `ok idle`, `ok ready` or `ok running` | Reports the session state |
| `reset` | `ok` | Turns the main output off, resets and deregisters every module, and returns to `idle` |
| `baud <rate>` | `ok` | Changes the UART's baud rate, from 9600 to 1000000. The reply is sent at the old rate |


### Modules

| Command | Reply | Does |
|---|---|---|
| `detect [slot]` | `ok <slot> <type> ...` | Detects the module in each slot, or in one slot. An empty slot reads `none`, and a module Yukon does not recognise reads `unknown` |
| `reg <slot> <type> [name=value ...]` | `ok` | Registers a module in a slot, with any options |
| `unreg <slot>` | `ok` | Removes a slot's registration |
| `init [allow=<flags>]` | `ok` | Checks the registered modules against those fitted, then sets them up |

`init` reports a `VerificationError` if the fitted modules do not match those registered. Its `allow=` option relaxes that check, taking one or more of these flags separated by commas, such as `allow=unregistered,none`:

| Flag | Allows |
|---|---|
| `unregistered` | Slots with a module fitted but not registered |
| `undetected` | Slots with a module registered but not detected |
| `discrepancies` | Slots where the module detected differs from the one registered |
| `none` | No modules registered at all |

These are the module types `reg` accepts, and their options:

| Type | Options |
|---|---|
| `big_motor` | `freq=` the motor's PWM frequency, `encoder=0` to leave the encoder unused, `cpr=` the encoder's counts per revolution, `direction=1` to reverse the encoder's count, for a motor whose encoder counts backwards |
| `dual_motor` | `freq=` the motors' PWM frequency, `current_limit=` in amps |
| `quad_servo_direct` | None |
| `quad_servo_reg` | `halt_on_not_pgood=1` to stop when the regulator loses power good |
| `dual_output` | `halt_on_not_pgood=1` |
| `bench_power` | `halt_on_not_pgood=1` |

`detect` can also report `audio_amp`, `led_strip`, `mech_key`, `micro_sd`, `pot`, `rm2_wireless` and `serial_servo`.


### Power

| Command | Reply | Does |
|---|---|---|
| `on` | `ok` | Turns on the main output, which powers the module slots |
| `off` | `ok` | Disables every module, then turns the main output off |
| `en <slot> 0` or `1` | `ok` | Disables or enables one module, such as a Big Motor's driver or a Quad Servo Regulated's regulator |

`on` only turns on the main output. Enable each module with `en` afterwards, as the Python examples do.


### Driving

| Command | Reply | Does |
|---|---|---|
| `m <channel> <speed>` | `ok` | Sets a motor's speed |
| `m <channel> stop`, `coast` or `brake` | `ok` | Stops a motor in that way |
| `s <channel> <degrees>` | `ok` | Sets a servo's value |
| `s <channel> off` | `ok` | Turns a servo's signal off, so it goes limp |
| `o <channel> 0` or `1` | `ok` | Switches an output of a Dual Switched Output module |
| `v <slot> <volts>` | `ok` | Sets a Bench Power module's output voltage |
| `led <a or b> 0` or `1` | `ok` | Sets one of Yukon's two user LEDs |


### Reading

| Command | Reply | Does |
|---|---|---|
| `r <name> [<name> ...]` | `ok <value> ...` | Reads each value, in order |
| `stream <hz> <name> [<name> ...]` | `ok` | Sends `st` lines with these values, at a rate up to 200 per second, until stopped. Starting a stream replaces any running one |
| `stream 0` | `ok` | Stops the stream |

| Name | Value |
|---|---|
| `vin`, `vout`, `cur`, `temp` | Yukon's input voltage, output voltage, current and temperature |
| `out` | Whether the main output is on |
| `a`, `b`, `boot` | Whether a button is pressed |
| `<slot>.enc` | A Big Motor's encoder count |
| `<slot>.cur` | A Big Motor's current |
| `<slot>.temp` | A module's temperature |
| `<slot>.fault` | Whether a motor module reports a fault |
| `<slot>.pgood` | Whether a regulated module reports power good. `<slot>.pgood2` gives a Dual Switched Output's second output |
| `<slot>.v` | A Bench Power module's measured output voltage |
| `<channel>.speed`, `<channel>.servo` | The speed or servo value last set |

Yukon does not report button presses by itself, so read `a` and `b`, or include them in a stream.


### Settings

| Command | Reply | Does |
|---|---|---|
| `get <slot> <setting>` | `ok <value>` | Reads a setting |
| `set <slot> <setting> <value>` | `ok` | Changes a setting |

The one setting so far is `current_limit` on a Dual Motor module, in amps.


### Batches

Commands that share a line, such as `m 2 0.5; m 3 0.5`, are carried out together, so two wheels change speed at the same moment. Yukon checks every command in the line first, and carries out none of them if any is wrong. A batch gets one reply, either `ok` or the first error.

A batch cannot hold commands that reply with values: `?`, `state`, `detect`, `r`, `get` and `stream`. To send a command and read values in the same exchange, use a stream. A batch is checked against the state Yukon is in before it runs, so a batch cannot hold `on` followed by `en`.


## Failsafe and Faults

**The failsafe** stops everything when your program goes quiet. It is on from power-up, with a timeout of 500ms, so a robot is safe before your program has sent anything.

| Command | Reply | Does |
|---|---|---|
| `fs <ms>` | `ok` | Sets the failsafe timeout, from 50 to 10000ms |
| `fs 0` | `ok` | Turns the failsafe off |

Every line Yukon receives resets the timer, so send `ping` when you have nothing else to say. When the timer runs out while Yukon is `running`, it disables every module and turns the main output off, sends `ev failsafe`, and returns to `ready`. Send `on` and `en` to carry on.

**Closing the USB port** does the same straight away, and sends `ev disconnect`, if USB sent the most recent line. That way a computer briefly opening and closing the USB port cannot stop a robot that a Raspberry Pi is driving over the UART. The UART has no way to tell its program has gone, so the failsafe is what stops a robot driven over the UART.

**Faults.** Yukon checks its voltages, current and temperature continuously while `running`, along with any faults its modules report. If something is wrong, it turns the main output off, sends `ev fault` with the [error name](#errors) and a description, and returns to `ready`.

**The BOOT/USER button** acts as an emergency stop. Pressing it while Yukon is `running` does what `off` does, sends `ev boot`, and returns to `ready`.


## Errors

An error reply is `err <name> <text>`. The name is one word your program can test for, and the text explains the problem.

| Name | Cause |
|---|---|
| `OverVoltageError`, `UnderVoltageError`, `OverCurrentError`, `OverTemperatureError`, `FaultError`, `VerificationError`, `TimeoutError` | Yukon reported this problem, as the Python library would raise it. `UnderVoltageError` from `on` usually means there is no power on the XT30 connector |
| `UnknownCommand` | The first word is not a command |
| `BadArgument` | An argument is missing, extra, malformed or out of range |
| `BadSlot` | The slot or channel does not exist, or has no module of the right kind |
| `NotReady` | The command is not allowed in the current state |
| `Checksum` | The checksum does not match |
| `TooLong` | The line is over 256 characters, so it was ignored |


## Versions

`?` replies `ok yukon-control <protocol> <firmware>`, such as `ok yukon-control 1.0 0.1.0`. The protocol version's first number changes only when an existing command changes its meaning or is removed, and its second number when a command or name is added. Check the first number before going further, and stop if your program does not know it.
