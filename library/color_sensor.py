"""Color sensor uRemote helper. Works over USB CDC or a 115200-baud UART adapter."""
import argparse
import struct
import time
from uremote import uRemote

LABELS = ('unknown', 'black', 'white', 'red', 'green', 'blue', 'yellow', 'cyan', 'magenta', 'orange')


def decode_packet(packet):
    if len(packet) != 32:
        raise ValueError('Expected 32-byte sensor packet')
    return dict(mode=packet[0], flags=packet[1], sequence=struct.unpack_from('<H', packet, 2)[0],
                raw=struct.unpack_from('<4H', packet, 4),
                rgb=tuple(tuple(packet[12+i*3:15+i*3]) for i in range(4)),
                labels=tuple(LABELS[v] if v < len(LABELS) else 'unknown' for v in packet[24:28]),
                position=struct.unpack_from('<h', packet, 28)[0], mask=packet[30], phase=packet[31])


class ColorSensor:
    def __init__(self, port):
        self.remote = uRemote(port, baudrate=115200)

    def commands(self):
        return [self.remote.call('cmd', i) for i in range(self.remote.call('ncmd'))]

    def fixed(self, color=0):
        """color: 0 red, 1 green, 2 blue. Returns newest data; wait for valid flag."""
        self.remote.call('set_illumination', color)
        self.remote.call('set_mode', 0)

    def timing(self, settle_us=3000, measure_us=1000, off_us=3000):
        """Set minimum settling, illuminated measurement window, and off delay."""
        for value, minimum in ((settle_us, 500), (measure_us, 100), (off_us, 100)):
            if not isinstance(value, int) or not minimum <= value <= 50000:
                raise ValueError('Timing values are in microseconds and must be within range')
        config = bytearray(self.remote.call('get_config'))
        if len(config) != 20 or config[:2] != b'\x02\x00':
            raise ValueError('Requires color sensor firmware 1.1 / config schema 2')
        struct.pack_into('<H', config, 5, settle_us)
        struct.pack_into('<HH', config, 16, measure_us, off_us)
        self.remote.call('set_config', bytes(config))

    def start_fixed_sweep(self):
        """Start collecting per-detector bounds; requires fixed mode."""
        self.remote.call('calibrate_fixed', 1)

    def finish_fixed_sweep(self):
        self.remote.call('calibrate_fixed', 0)

    def cancel_fixed_sweep(self):
        self.remote.call('calibrate_fixed', 2)

    def fixed_values(self):
        """Four scaled reflectance bytes: black 0, white 255."""
        return tuple(self.remote.call('get_fixed_values'))

    def set_color_sample(self, label, rgb_reference):
        """Store twelve normalized reference bytes for a chromatic label (3..9)."""
        self.remote.call('set_color_sample', label, bytes(rgb_reference))

    def scanning(self):
        self.remote.call('set_mode', 1)

    def read(self):
        return decode_packet(self.remote.call('all'))

    def close(self):
        self.remote.close()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('port', help='e.g. /dev/cu.usbmodemXXXX, /dev/ttyACM0 or COM5')
    parser.add_argument('--mode', choices=['fixed', 'rgb'], default='rgb')
    parser.add_argument('--color', choices=['red', 'green', 'blue'], default='red')
    args = parser.parse_args()
    sensor = ColorSensor(args.port)
    try:
        print('Commands:', sensor.commands())
        sensor.fixed(['red', 'green', 'blue'].index(args.color))
        if args.mode == 'rgb':
            sensor.scanning()
        while True:
            packet = sensor.read()
            if packet['flags'] & 1:
                print(packet)
            time.sleep(0.1)
    except KeyboardInterrupt:
        pass
    finally:
        sensor.close()
