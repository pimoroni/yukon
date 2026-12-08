include("$(PORT_DIR)/boards/manifest.py")

freeze("$(BOARD_DIR)/../frozen/")

require("sdcard")

# USB HID devices
require("usb-device-hid")
require("usb-device-keyboard")

require("bundle-networking")

# Bluetooth
require("aioble")
