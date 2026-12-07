# Bluetooth Controllers - Library Reference <!-- omit in toc -->

This is the library reference for pairing Bluetooth game pads and keyboards straight to a Yukon fitted with the [RM2 Wireless Module](modules/rm2_wireless.md), with no phone or computer in between.

**:warning: This feature is experimental. The `bluetooth_controllers` library and the `btclassic` module described below may change in a later release.**

- [Getting Started](#getting-started)
- [Supported Controllers](#supported-controllers)
- [Pairing](#pairing)
- [Limitations](#limitations)
- [`bluetooth_controllers` Reference](#bluetooth_controllers-reference)
- [`btclassic` Reference](#btclassic-reference)
  - [Constants](#constants)
  - [Functions](#functions)


## Getting Started

Game pads and keyboards use Bluetooth Classic, which MicroPython's own `bluetooth` module does not offer. The wireless build of the Yukon firmware adds a `btclassic` module for this, and the `bluetooth_controllers` library builds on it. The wireless firmware with filesystem includes the library. Otherwise copy the `lib/bluetooth_controllers` folder of this repository to the board's `lib` directory.

A `Connection` keeps one controller connected, and a mapping function from `gamepad_mappings` gives a `Gamepad` that reads a pad's controls by name.

```python
from bluetooth_controllers.connection import Connection, is_gamepad
from bluetooth_controllers.gamepad_mappings import create_8bitdo_sn30_pro_plus_xinput

connection = Connection(is_gamepad, "/gamepad_key.txt")
pad = create_8bitdo_sn30_pro_plus_xinput()

# Initialise the RM2 Wireless Module with Yukon, then
connection.start()

while True:
    if connection.update():
        pad.update()
        speed = pad.read_axis("R2")
```

The [RM2 Wireless examples](../examples/modules/rm2_wireless/README.md) show this in full.


## Supported Controllers

Any Bluetooth Classic HID device should connect, but each game pad lays out its report differently, so a pad needs a mapping before its controls can be read by name. These pads and modes have mappings:

| Controller | Modes |
|---|---|
| 8BitDo Lite | X-input, Switch |
| 8BitDo SN30 Pro+ | X-input, Switch, Android, macOS |
| 8BitDo SN30 | X-input |

8BitDo pads pick their mode from the button held while switching them on: **X** for X-input, **Y** for Switch, **B** for Android and **A** for macOS. Each mode appears as a different device with its own address, so each mode is paired separately.

The 8BitDo SN30 also offers Switch mode, but switches itself off about 20 seconds after connecting in that mode, since it expects a reply that only a Nintendo Switch gives.

Keyboards share a common report layout, so most Bluetooth Classic keyboards should work without a mapping. Characters are typed for a US layout. Bluetooth Low Energy (BLE) pads and keyboards are not supported.


## Pairing

Put the controller into pairing mode, as described in its manual, and start the program. With no controller assigned, a `Connection` searches for one in pairing mode and pairs with it. It then saves the controller's link key to its file, which assigns that controller. From then on the controller reconnects by itself whenever it is switched on, without pairing again. If it stayed on while Yukon restarted, the `Connection` pages it until it answers.

To pair a different controller, call `start(pair=True)`. The examples do this when **A** is held while they start. The new controller replaces the old one in the file once it pairs, and until then the old one stays assigned for the next start.

A controller that has since been paired with another device, such as a phone, has to be paired with Yukon again.


## Limitations

* One controller is connected at a time, and a `Connection` keeps the key of only its assigned controller.
* A controller only sends a report when one of its controls changes, so a control held still looks the same as a controller that has lost its connection. A `Connection` sets the supervision timeout to 2 seconds by default, so a lost connection is noticed within a few seconds. Stop any motors while `update()` returns `False`.
* A controller can refuse the shorter timeout, and a `Connection` prints a message if it does. A lost connection to that controller takes 20 seconds to notice.
* While a `Connection` has no controller assigned, another controller that was paired with Yukon before can connect by itself and becomes the assigned one. Switch other paired controllers off while pairing.


## `bluetooth_controllers` Reference

```python
# bluetooth_controllers.connection
is_gamepad(device_class: int) -> bool
is_keyboard(device_class: int) -> bool
address_text(address: bytes) -> str
Connection(accept: Callable, key_file: str, supervision_ms: int | None=2000, inquiry_ms: int=8000,
           connect_timeout_ms: int=20000, retry_interval_ms: int=15000)
Connection.start(pair: bool=False) -> None
Connection.stop() -> None
Connection.update() -> bool
Connection.is_connected() -> bool

# bluetooth_controllers.gamepad
Gamepad.update() -> int
Gamepad.reset() -> None
Gamepad.has_button(name: str) -> bool
Gamepad.has_axis(name: str) -> bool
Gamepad.read_button(name: str) -> bool
Gamepad.read_axis(name: str) -> float
Gamepad.on_button(name: str, pressed: Callable=None, released: Callable=None) -> None
Gamepad.on_axis(name: str, changed: Callable) -> None

# bluetooth_controllers.keyboard
Keyboard.update() -> None
Keyboard.reset() -> None
Keyboard.typed() -> str
Keyboard.shifted() -> bool
Keyboard.on_key(callback: Callable) -> None
```

`update()` on a `Connection` takes one step towards having the controller connected and returns whether it is, without waiting, so call it on every pass of the program's loop. `update()` on a `Gamepad` or `Keyboard` decodes every report received since the last call, and should only be called while connected.

A `Gamepad` comes from one of the mapping functions in `gamepad_mappings`, one for each pad and mode in [Supported Controllers](#supported-controllers). Sticks are read as -1.0 to 1.0 and triggers as 0.0 to 1.0, and a direction pad as the buttons `Up`, `Down`, `Left` and `Right`. Buttons are named for the pad's labels, with alternative names such as `LB` for `L1` and `Start` for `Plus`.


## `btclassic` Reference

Every setting and result is cleared when Bluetooth is switched off, which also happens on a soft reset.

Addresses are 6 byte `bytes` objects, in the order a Bluetooth address is normally written.

### Constants

```python
STATE_DISCONNECTED = 0
STATE_CONNECTING = 1
STATE_CONNECTED = 2
STATE_FAILED = 3
```


### Functions

```python
# Searching
inquiry_start(duration_ms: int=5120, names: bool=False) -> None
inquiry_active() -> bool
inquiry_results() -> list[tuple[bytes, int, int | None, str | None]]

# Connecting
connect(address: bytes) -> None
disconnect() -> None
state() -> tuple[int, int]
connectable() -> bool
connectable(enable: bool) -> None

# Reports
report() -> tuple[int, bytes] | None
report_descriptor() -> bytes | None
send_report(report_id: int, data: bytes) -> None

# Connection Supervision
supervision_timeout() -> int
supervision_timeout(timeout_ms: int) -> None
supervised() -> bool

# Link Keys
link_keys() -> list[tuple[bytes, bytes, int]]
link_keys_received() -> int
add_link_key(address: bytes, key: bytes, key_type: int) -> None
remove_link_key(address: bytes) -> None
```

`inquiry_start()` searches for controllers in pairing mode, for a duration rounded to the nearest 1.28 seconds. With `names=True` it then asks each controller found without a name for one, which can take seconds per controller. `inquiry_results()` gives one `(address, class_of_device, rssi, name)` tuple per controller, with `None` for an RSSI or name that was not given.

`connect()` connects to a controller, pairing if it asks. `state()` returns one of the state constants, then the status code of the last failure. If a controller has forgotten its pairing since the last connection, `connect()` drops the old key and tries once more.

`connectable()` sets whether controllers can connect to Yukon by themselves. It starts off, so link keys can be loaded with `add_link_key()` before a controller tries to reconnect.

`report()` returns the next input report as `(sequence_number, data)`, or `None` if none is waiting. Up to eight are queued, and the oldest is dropped when the queue is full. Reports longer than 80 bytes are cut short. `send_report()` sends an output report of up to 80 bytes, such as one to set a pad's rumble motors. A report sent before the previous one has gone out replaces it.

`supervision_timeout()` sets how long, in milliseconds, a silent connection is kept before it counts as lost, for the connection that is open and every later one. The range is 1 to 40959, and 0 returns later connections to the default of 20 seconds. Only the device in charge of a connection can set this, so Yukon asks to take charge first. `supervised()` returns whether the current connection accepted the setting, so a program can check it before relying on it.

`link_keys()` returns every stored key as `(address, key, key_type)`, ready to save. `link_keys_received()` counts the keys received since Bluetooth was switched on, so a rise means a new pairing to save.
