"""
engine_client.py
================
Python test client for the OrderMatcher TCP gateway.

USAGE
-----
  # 1. Build and start the engine (in another terminal):
  #    .\\build\\Release\\engine_runner.exe          (Windows)
  #    ./build/engine_runner                       (Linux)
  #
  # 2. Run this script:
  #    python engine_client.py                    (automated integration test)
  #    python engine_client.py --interactive      (manual REPL)
  #    python engine_client.py --stress 10000     (stress: send N orders)
  #    python engine_client.py --host 127.0.0.1 --port 9001

WIRE PROTOCOL  (matches wire_protocol.hpp exactly, all little-endian)
----------------------------------------------------------------------
  WireNewOrder    (28 bytes):  B B 2x I I Q Q
    msg_type=0x01, side(0=BUY/1=SELL), pad[2], price, qty, order_id, cl_ord_id

  WireCancelOrder (16 bytes):  B 7x Q
    msg_type=0x02, pad[7], order_id

  WireModifyOrder (20 bytes):  B 3x I I Q
    msg_type=0x03, pad[3], new_price, new_qty, order_id

  WireExecReport  (32 bytes):  B 3x I I I Q Q
    msg_type, pad[3], fill_price, fill_qty, leaves_qty, order_id, trade_id
"""

import socket
import struct
import time
import threading
import argparse
import sys
from dataclasses import dataclass
from typing import Optional, List

# Wire Protocol Constants
NEW_ORDER    = 0x01
CANCEL_ORDER = 0x02
MODIFY_ORDER = 0x03

EXEC_ACK        = 0xA1
EXEC_PARTIAL    = 0xA2
EXEC_FILL       = 0xA3
EXEC_CANCEL_ACK = 0xA4
EXEC_REJECT     = 0xA5

EXEC_TYPE_NAMES = {
    EXEC_ACK:        "EXEC_ACK       ",
    EXEC_PARTIAL:    "EXEC_PARTIAL   ",
    EXEC_FILL:       "EXEC_FILL      ",
    EXEC_CANCEL_ACK: "EXEC_CANCEL_ACK",
    EXEC_REJECT:     "EXEC_REJECT    ",
}

# '<' = little-endian (matches x86 native layout used by the C++ engine)
FMT_NEW_ORDER    = "<BB2xIIQQ"   # 28 bytes
FMT_CANCEL_ORDER = "<B7xQ"       # 16 bytes
FMT_MODIFY_ORDER = "<B3xIIQ"     # 20 bytes
FMT_EXEC_REPORT  = "<B3xIIIQQ"   # 32 bytes

EXEC_REPORT_SIZE = struct.calcsize(FMT_EXEC_REPORT)  # == 32


# Data classes
@dataclass
class ExecReport:
    msg_type:   int
    fill_price: int
    fill_qty:   int
    leaves_qty: int
    order_id:   int
    trade_id:   int

    def type_name(self) -> str:
        return EXEC_TYPE_NAMES.get(self.msg_type, f"UNKNOWN(0x{self.msg_type:02X})")

    def __str__(self) -> str:
        return (
            f"  \033[36m{self.type_name()}\033[0m  "
            f"order={self.order_id:<6}  "
            f"fill_price={self.fill_price:<6}  "
            f"fill_qty={self.fill_qty:<5}  "
            f"leaves={self.leaves_qty:<5}  "
            f"trade={self.trade_id}"
        )


# EngineClient — wraps a single TCP session to the OrderGateway
class EngineClient:
    def __init__(self, host: str = "127.0.0.1", port: int = 9001, timeout: float = 2.0):
        self._host    = host
        self._port    = port
        self._timeout = timeout
        self._sock: Optional[socket.socket] = None

    def connect(self):
        self._sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        # Disable Nagle — same setting the engine uses, gives fastest round-trip
        self._sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        self._sock.settimeout(self._timeout)
        self._sock.connect((self._host, self._port))
        print(f"\033[32m[+] Connected to {self._host}:{self._port}\033[0m")

    def disconnect(self):
        if self._sock:
            self._sock.close()
            self._sock = None
        print("\033[90m[-] Disconnected\033[0m")

    # ── Inbound message senders ───────────────────────────────────────────────

    def send_new_order(self, order_id: int, price: int, qty: int,
                       side: int, cl_ord_id: int = 0):
        """
        side: 0 = BUY, 1 = SELL
        price / qty: raw uint32 (match your engine's fixed-point convention)
        """
        payload = struct.pack(FMT_NEW_ORDER, NEW_ORDER, side, price, qty, order_id, cl_ord_id)
        self._sock.sendall(payload)

    def send_cancel(self, order_id: int):
        payload = struct.pack(FMT_CANCEL_ORDER, CANCEL_ORDER, order_id)
        self._sock.sendall(payload)

    def send_modify(self, order_id: int, new_price: int, new_qty: int):
        payload = struct.pack(FMT_MODIFY_ORDER, MODIFY_ORDER, new_price, new_qty, order_id)
        self._sock.sendall(payload)

    # ── Outbound report readers ───────────────────────────────────────────────

    def recv_report(self) -> Optional[ExecReport]:
        """Block until one WireExecReport (32 bytes) arrives, or return None on timeout."""
        try:
            data = self._recv_exactly(EXEC_REPORT_SIZE)
        except (socket.timeout, ConnectionResetError, BrokenPipeError, OSError):
            return None
        if not data:
            return None
        fields = struct.unpack(FMT_EXEC_REPORT, data)
        return ExecReport(
            msg_type   = fields[0],
            fill_price = fields[1],
            fill_qty   = fields[2],
            leaves_qty = fields[3],
            order_id   = fields[4],
            trade_id   = fields[5],
        )

    def recv_reports(self, count: int, timeout: float = 1.0) -> List[ExecReport]:
        """Receive up to `count` reports within `timeout` seconds."""
        old_timeout = self._sock.gettimeout()
        self._sock.settimeout(timeout)
        reports = []
        for _ in range(count):
            r = self.recv_report()
            if r is None:
                break
            reports.append(r)
        self._sock.settimeout(old_timeout)
        return reports

    def _recv_exactly(self, n: int) -> bytes:
        buf = bytearray()
        while len(buf) < n:
            chunk = self._sock.recv(n - len(buf))
            if not chunk:
                raise ConnectionResetError("Connection closed by engine")
            buf += chunk
        return bytes(buf)

# Stress test — flood the engine and measure raw throughput
def run_stress(host: str, port: int, n: int):
    print(f"\n\033[1;33m[Stress] Sending {n:,} orders (alternating BUY/SELL @ price=10000)...\033[0m")
    client = EngineClient(host, port, timeout=15.0)
    try:
        client.connect()
    except ConnectionRefusedError:
        print(f"\033[31m[!] Could not connect to {host}:{port}\033[0m")
        return

    fill_count = 0
    stop_reader = threading.Event()

    def reader():
        nonlocal fill_count
        while not stop_reader.is_set():
            r = client.recv_report()
            if r is not None and r.msg_type in (EXEC_FILL, EXEC_PARTIAL):
                fill_count += 1

    t = threading.Thread(target=reader, daemon=True)
    t.start()

    t0 = time.perf_counter()
    for i in range(n):
        side = i % 2  # alternating BUY SELL BUY SELL... → every pair matches
        client.send_new_order(order_id=i + 1, price=10000, qty=1, side=side)
    t1 = time.perf_counter()

    elapsed = t1 - t0
    rate = n / elapsed

    # Wait briefly for fills to arrive
    time.sleep(0.5)
    stop_reader.set()

    print(f"  Orders sent  : {n:,}")
    print(f"  Elapsed      : {elapsed*1000:.1f} ms")
    print(f"  Send rate    : \033[32m{rate/1000:.1f}K orders/sec\033[0m  (gateway ingest)")
    print(f"  Fill reports : {fill_count:,}  (expected ~{n:,})")

    client.disconnect()

def run_interactive(host: str, port: int):
    client = EngineClient(host, port, timeout=0.5)
    try:
        client.connect()
    except ConnectionRefusedError:
        print(f"\033[31m[!] Could not connect to {host}:{port}\033[0m")
        return

    print("\n\033[1mCommands:\033[0m")
    print("  buy  <id> <price> <qty>")
    print("  sell <id> <price> <qty>")
    print("  cancel <id>")
    print("  modify <id> <new_price> <new_qty>")
    print("  quit\n")

    # Background reader — prints exec reports as they arrive
    def reader():
        while True:
            r = client.recv_report()
            if r is None:
                continue
            print(f"\n\033[36m[EXEC REPORT]\033[0m{r}\n> ", end="", flush=True)

    threading.Thread(target=reader, daemon=True).start()

    while True:
        try:
            raw = input("> ").strip()
        except (EOFError, KeyboardInterrupt):
            break
        parts = raw.split()
        if not parts:
            continue
        cmd = parts[0].lower()
        try:
            if cmd in ("buy", "sell") and len(parts) == 4:
                side = 0 if cmd == "buy" else 1
                client.send_new_order(int(parts[1]), int(parts[2]), int(parts[3]), side)
                print(f"  Sent {cmd.upper()} order")
            elif cmd == "cancel" and len(parts) == 2:
                client.send_cancel(int(parts[1]))
                print(f"  Sent CANCEL for id={parts[1]}")
            elif cmd == "modify" and len(parts) == 4:
                client.send_modify(int(parts[1]), int(parts[2]), int(parts[3]))
                print(f"  Sent MODIFY for id={parts[1]}")
            elif cmd == "quit":
                break
            else:
                print("  Unrecognized command. See usage above.")
        except ValueError:
            print("  All arguments must be integers.")
        except Exception as e:
            print(f"  Error: {e}")

    client.disconnect()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(
        description="OrderMatcher Python client — stress / interactive")
    parser.add_argument("--host",        default="127.0.0.1",
                        help="Engine host (default: 127.0.0.1)")
    parser.add_argument("--port",        default=9001, type=int,
                        help="Engine TCP port (default: 9001)")
    parser.add_argument("--interactive", action="store_true",
                        help="Launch interactive order REPL")
    parser.add_argument("--stress",      type=int, metavar="N",
                        help="Stress test: send N alternating BUY/SELL orders")
    args = parser.parse_args()

    if args.interactive:
        run_interactive(args.host, args.port)
    elif args.stress:
        run_stress(args.host, args.port, args.stress)