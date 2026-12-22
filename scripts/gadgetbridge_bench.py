"""Bench stand-in for Gadgetbridge Chronvs, over the PC's Bluetooth.

Finds the watch while it advertises (a periodic window every 3 min, or
Ajustes > Hora pelo celular), connects to the Nordic UART service and
behaves like the fork: sends the time and the hello line
GB({"t":"chronvs","v":1,"log":1}), then prints every line the watch sends.
chronvs-log lines are written to the log file as the fork would.

    python scripts/gadgetbridge_bench.py [--seconds 60] [--log chronvs-bench.log]
        [--send 'GB({"t":"notify",...})'] [--no-time]

Needs `pip install bleak`. Only one central at a time: keep the phone's
Gadgetbridge away or disconnected while this runs.
"""
import argparse
import asyncio
import json
import sys
import time

from bleak import BleakClient, BleakScanner
from bleak.exc import BleakError

UART_RX = "6e400002-b5a3-f393-e0a9-e50e24dcca9e"  # watch receives (write)
UART_TX = "6e400003-b5a3-f393-e0a9-e50e24dcca9e"  # watch sends (notify)
NAMES = ("Bangle.js Chronvs", "Chronvs")


async def write_line(client, text):
    data = text.encode("utf-8")
    for i in range(0, len(data), 20):  # Gadgetbridge without a high MTU
        await client.write_gatt_char(UART_RX, data[i:i + 20], response=False)
        await asyncio.sleep(0.01)


async def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--seconds", type=float, default=60, help="how long to stay connected")
    parser.add_argument("--scan", type=float, default=200, help="how long to look for the watch")
    parser.add_argument("--log", default="chronvs-bench.log", help="file for the chronvs-log lines")
    parser.add_argument("--send", action="append", default=[], help="extra line to send (repeatable)")
    parser.add_argument("--no-time", action="store_true", help="do not send setTime")
    parser.add_argument("--no-hello", action="store_true", help="behave like the official Gadgetbridge")
    parser.add_argument("--attempts", type=int, default=3, help="connections to try")
    args = parser.parse_args()

    deadline_scan = time.monotonic() + args.scan
    for attempt in range(1, args.attempts + 1):
        try:
            await session(args, deadline_scan)
            return
        except BleakError as error:
            # A window found near its end closes before the services load.
            print(f"Attempt {attempt} failed: {error}", flush=True)
            deadline_scan = time.monotonic() + args.scan
    sys.exit("Could not connect to the watch")


async def session(args, deadline_scan):
    print(f"Looking for {NAMES[0]} for up to {deadline_scan - time.monotonic():.0f} s...", flush=True)
    started = time.monotonic()
    device = await BleakScanner.find_device_by_filter(
        lambda d, adv: (adv.local_name or d.name or "").startswith(NAMES),
        timeout=max(1.0, deadline_scan - time.monotonic()))
    if device is None:
        sys.exit("Watch not found (is a Bluetooth window open?)")
    print(f"Found {device.address} after {time.monotonic() - started:.1f} s", flush=True)

    buffer = bytearray()
    expected = None
    log = open(args.log, "a", encoding="utf-8")

    def on_line(line):
        nonlocal expected
        stamp = time.strftime("%H:%M:%S")
        try:
            message = json.loads(line)
        except ValueError:
            print(f"{stamp} RX {line}", flush=True)
            return
        if message.get("t") != "chronvs-log":
            print(f"{stamp} RX {line}", flush=True)
            return
        position, lost = message["p"], message.get("lost", 0)
        if expected is not None and position < expected:
            log.write(f"{stamp} -- relógio reiniciado --\n")
        missing = lost + (position - lost - expected if expected is not None and position - lost > expected else 0)
        if missing:
            log.write(f"{stamp} -- {missing} bytes perdidos --\n")
        expected = position + len(message["msg"].encode("utf-8"))
        for entry in message["msg"].splitlines():
            log.write(f"{stamp} {entry}\n")
            print(f"{stamp} LOG {entry}", flush=True)
        log.flush()

    def on_notify(_, data):
        buffer.extend(data)
        while b"\n" in buffer:
            raw, _, rest = bytes(buffer).partition(b"\n")
            buffer[:] = rest
            on_line(raw.rstrip(b"\r").decode("utf-8", "replace"))

    async with BleakClient(device) as client:
        print(f"Connected; MTU {client.mtu_size}", flush=True)
        await client.start_notify(UART_TX, on_notify)
        if not args.no_time:
            now = int(time.time())
            await write_line(client, f"\x10setTime({now});E.setTimeZone(-3.0);\n")
        if not args.no_hello:
            await write_line(client, '\x10GB({"t":"chronvs","v":1,"log":1})\n')
        for extra in args.send:
            await write_line(client, "\x10" + extra + "\n")
        print(f"Listening for {args.seconds:.0f} s (the watch may close its window first)", flush=True)
        deadline = time.monotonic() + args.seconds
        while client.is_connected and time.monotonic() < deadline:
            await asyncio.sleep(0.2)
        print("Disconnected" if not client.is_connected else "Done", flush=True)
    log.close()


if __name__ == "__main__":
    asyncio.run(main())
