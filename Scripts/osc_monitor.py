#!/usr/bin/env python3
"""Minimal OSC UDP monitor, for manually testing the Encoder's OSC Out feature.

No external dependencies - parses OSC 1.0 messages/bundles with just the standard
library, so it runs with any Python 3 install.

Usage:
    python3 osc_monitor.py [port]

Default port is 50002, matching the Encoder's default "standard" external OSC port.
"""

import datetime
import socket
import struct
import sys


def read_osc_string(data, offset):
    end = data.index(b'\x00', offset)
    s = data[offset:end].decode('utf-8', errors='replace')
    next_offset = end + 1
    pad = (4 - (next_offset % 4)) % 4
    return s, next_offset + pad


def parse_osc_message(data, offset=0):
    address, offset = read_osc_string(data, offset)
    type_tags, offset = read_osc_string(data, offset)

    args = []
    if type_tags.startswith(','):
        for tag in type_tags[1:]:
            if tag == 'i':
                args.append(struct.unpack_from('>i', data, offset)[0])
                offset += 4
            elif tag == 'f':
                args.append(round(struct.unpack_from('>f', data, offset)[0], 6))
                offset += 4
            elif tag == 's':
                s, offset = read_osc_string(data, offset)
                args.append(s)
            elif tag == 'b':
                blob_len = struct.unpack_from('>i', data, offset)[0]
                offset += 4 + blob_len
                offset += (4 - (offset % 4)) % 4
                args.append(f'<blob {blob_len} bytes>')
            elif tag == 'T':
                args.append(True)
            elif tag == 'F':
                args.append(False)
            elif tag == 'N':
                args.append(None)
            else:
                args.append(f'<unsupported type tag "{tag}">')
                break

    return address, args, offset


def parse_osc_packet(data):
    """Returns a list of (address, args) tuples - handles plain messages and bundles."""
    if data[:8] == b'#bundle\x00':
        messages = []
        offset = 16  # "#bundle\0" (8 bytes) + timetag (8 bytes)
        while offset < len(data):
            elem_len = struct.unpack_from('>i', data, offset)[0]
            offset += 4
            messages.extend(parse_osc_packet(data[offset:offset + elem_len]))
            offset += elem_len
        return messages

    address, args, _ = parse_osc_message(data)
    return [(address, args)]


def main():
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 50002

    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind(('0.0.0.0', port))

    print(f'Listening for OSC messages on UDP port {port}... (Ctrl+C to stop)')

    try:
        while True:
            data, addr = sock.recvfrom(65535)
            timestamp = datetime.datetime.now().strftime('%H:%M:%S.%f')[:-3]
            try:
                for address, args in parse_osc_packet(data):
                    args_str = ' '.join(repr(a) for a in args)
                    print(f'[{timestamp}] {addr[0]}:{addr[1]}  {address}  {args_str}')
            except Exception as e:
                print(f'[{timestamp}] {addr[0]}:{addr[1]}  <failed to parse: {e}>  raw={data!r}')
    except KeyboardInterrupt:
        print('\nStopped.')
    finally:
        sock.close()


if __name__ == '__main__':
    main()
