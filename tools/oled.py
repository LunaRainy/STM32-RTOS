"""Print an OLED command or send it with pyserial."""
import argparse


def frame(state):
    payload = bytes([0xA5, state])
    crc = 0
    for byte in payload:
        crc ^= byte
        for _ in range(8):
            crc = ((crc << 1) ^ (7 if crc & 128 else 0)) & 255
    return payload + bytes([crc, 13, 10])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("state", type=int, choices=[0, 1])
    parser.add_argument("--port")
    parser.add_argument("--baud", type=int, default=115200)
    args = parser.parse_args()
    data = frame(args.state)
    print(data.hex(" "))
    if args.port:
        import serial
        with serial.Serial(args.port, args.baud, write_timeout=1) as uart:
            uart.write(data)
            uart.flush()
