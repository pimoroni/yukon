# Reads and writes the link keys of paired controllers, kept in a file on the board's filesystem so
# a controller pairs once. Putting the keys into the Bluetooth stack is left to Connection.
#
# Each line holds a controller's address and key in hex, then the key type in decimal, separated by
# spaces. Delete the file to forget the controller.


def read(path):
    """
    Read the keys in the file at path, as (address, key, key_type) tuples. A missing file gives
    none, and a damaged line is skipped.
    """
    entries = []
    try:
        with open(path) as f:
            for line in f:
                parts = line.split()
                if len(parts) != 3:
                    continue
                try:
                    entries.append((bytes.fromhex(parts[0]), bytes.fromhex(parts[1]), int(parts[2])))
                except ValueError:
                    continue
    except OSError:
        pass
    return entries


def write(path, entries):
    """Write the (address, key, key_type) tuples to the file at path, replacing what it held."""
    with open(path, "w") as f:
        for address, key, key_type in entries:
            f.write("%s %s %d\n" % (address.hex(), key.hex(), key_type))
