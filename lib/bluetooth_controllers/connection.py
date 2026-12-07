# Keeps one Bluetooth controller connected to the board, through the btclassic module. A Connection
# is assigned one controller, whose link key it keeps in a file. It pages that controller until it
# connects, or searches for a new one in pairing mode when none is assigned. Decoding the
# controller's reports is left to Gamepad and Keyboard.
#
# update() takes one step at a time and never blocks, so a program can keep its own loop running,
# and its motors monitored, while a controller is found.
import bluetooth
import btclassic
from time import ticks_ms, ticks_diff
from bluetooth_controllers import link_keys

PERIPHERAL_CLASS = 0x05             # The major device class of keyboards, mice and game pads
KEYBOARD_BIT = 0x10                 # The bit of the minor device class that marks a keyboard
POINTING_BIT = 0x20                 # The bit of the minor device class that marks a mouse
SUPERVISION_CHECK_MS = 2000         # How long after connecting to check the supervision timeout took


def is_gamepad(device_class):
    """Check if a device class from an inquiry is a peripheral that is neither keyboard nor mouse."""
    minor = device_class >> 2
    return (device_class >> 8) & 0x1F == PERIPHERAL_CLASS and not minor & (KEYBOARD_BIT | POINTING_BIT)


def is_keyboard(device_class):
    """Check if a device class from an inquiry is a keyboard."""
    return (device_class >> 8) & 0x1F == PERIPHERAL_CLASS and (device_class >> 2) & KEYBOARD_BIT


def address_text(address):
    """The address written the usual way, such as E4:17:D8:FE:9D:61."""
    return ":".join("%02X" % b for b in address)


class Connection:
    def __init__(self, accept, key_file, supervision_ms=2000, inquiry_ms=8000,
                 connect_timeout_ms=20000, retry_interval_ms=15000):
        """
        Construct a Connection for the controllers that accept() matches by device class, such as
        is_gamepad, keeping the assigned controller's link key in the file at key_file.

        supervision_ms= sets how long a silent controller keeps its connection before it counts as
        lost, or None to leave the 20 second default. A controller only reports when a control
        changes, so this bounds how long a program can act on the last report of one that has gone.
        """
        self.__accept = accept
        self.__key_file = key_file
        self.__supervision_ms = supervision_ms
        self.__inquiry_ms = inquiry_ms
        self.__connect_timeout_ms = connect_timeout_ms
        self.__retry_interval_ms = retry_interval_ms
        self.__ble = bluetooth.BLE()
        self.__assigned = None              # The address of the assigned controller
        self.__saved = None                 # The (address, key, key_type) last written to the file
        self.__keys_received = 0            # btclassic's count of new keys when last checked
        self.__searching = False            # Whether an inquiry was started and not yet read
        self.__attempt_started = None       # When the current connect() began, if one is ours
        self.__last_page = None             # When the assigned controller was last paged
        self.__connected_at = None          # When the current connection opened
        self.__supervision_checked = False  # Whether the current connection's supervision was checked

    def start(self, pair=False):
        """
        Switch Bluetooth on and load the assigned controller's key. With pair=True the key is left
        unloaded, so a new controller in pairing mode is searched for, and the file is only
        replaced once one pairs.
        """
        self.__ble.active(True)
        if self.__supervision_ms is not None:
            btclassic.supervision_timeout(self.__supervision_ms)
        self.__keys_received = btclassic.link_keys_received()

        entries = link_keys.read(self.__key_file)
        if entries and not pair:
            try:
                btclassic.add_link_key(*entries[0])
                self.__assigned = entries[0][0]
                self.__saved = entries[0]
                print("Assigned controller:", address_text(self.__assigned))
            except ValueError:
                print("Ignoring a damaged key in", self.__key_file)

        btclassic.connectable(True)         # Only now let the controller connect by itself

    def stop(self):
        """Disconnect the controller and switch Bluetooth off."""
        btclassic.disconnect()
        self.__ble.active(False)

    def is_connected(self):
        return btclassic.state()[0] == btclassic.STATE_CONNECTED

    def update(self):
        """Take one step towards having the controller connected. Returns whether it is."""
        self.__save_new_key()
        state = btclassic.state()[0]
        now = ticks_ms()

        if state == btclassic.STATE_CONNECTED:
            self.__attempt_started = None
            self.__check_supervision(now)
            return True
        self.__connected_at = None

        # Check if a connection is still being made
        if state == btclassic.STATE_CONNECTING:
            # Give up on one of ours that has taken too long, so the next one can start
            if self.__attempt_started is not None and ticks_diff(now, self.__attempt_started) > self.__connect_timeout_ms:
                self.__attempt_started = None
                btclassic.disconnect()
            return False
        self.__attempt_started = None

        if self.__assigned is not None:
            # A controller switched on connects by itself, but one that lost the board while staying
            # on waits to be paged. Each page has to be given longer than it takes, about 8 seconds.
            if self.__last_page is None or ticks_diff(now, self.__last_page) > self.__retry_interval_ms:
                self.__last_page = now
                self.__connect(self.__assigned)
            return False

        self.__search()
        return False

    def __search(self):
        # Check if no inquiry of ours is running
        if not self.__searching:
            if not btclassic.inquiry_active():
                print("Looking for a controller in pairing mode ...")
                btclassic.inquiry_start(self.__inquiry_ms)
                self.__searching = True
            return

        # Check if the inquiry has finished
        if btclassic.inquiry_active():
            return
        self.__searching = False
        for address, device_class, rssi, name in btclassic.inquiry_results():
            if self.__accept(device_class):
                print("Found", name or "a controller", "at", address_text(address))
                self.__connect(address)
                return
        print("No controller found")

    def __connect(self, address):
        try:
            btclassic.connect(address)
            self.__attempt_started = ticks_ms()
        except RuntimeError as e:
            print("Could not connect to", address_text(address), "-", e)

    def __save_new_key(self):
        # Check if the stack has been given a key since the last look, from a pairing or a renewal
        received = btclassic.link_keys_received()
        if received == self.__keys_received:
            return
        self.__keys_received = received

        # The new key is whichever stored key differs from the one in the file
        newest = None
        for entry in btclassic.link_keys():
            if entry != self.__saved:
                newest = entry
        if newest is None:
            return

        # Keep only the new controller, so it is the one paged from now on
        for address, key, key_type in btclassic.link_keys():
            if address != newest[0]:
                btclassic.remove_link_key(address)
        link_keys.write(self.__key_file, [newest])
        self.__saved = newest
        self.__assigned = newest[0]

        # A controller pairing by itself is still connecting, and paging it now races that and gets
        # its own connection refused, which switches some pads off. So the first page waits.
        self.__last_page = ticks_ms()
        print("Saved the link key for", address_text(self.__assigned) + ". From now on just switch it on.")

    def __check_supervision(self, now):
        if self.__connected_at is None:
            self.__connected_at = now
            self.__supervision_checked = False
            return

        # Check if the controller has had long enough to accept the supervision timeout
        if self.__supervision_ms is None or self.__supervision_checked:
            return
        if ticks_diff(now, self.__connected_at) > SUPERVISION_CHECK_MS:
            self.__supervision_checked = True
            if not btclassic.supervised():
                print("The controller refused the shorter supervision timeout. A lost connection takes 20 seconds to notice.")
