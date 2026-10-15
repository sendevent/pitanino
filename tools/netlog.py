#!/usr/bin/env python3
"""Print the board's log served over Wi-Fi (see main/net_log.c). Reconnects on reset."""
import socket, sys, time

host = sys.argv[1]
port = int(sys.argv[2]) if len(sys.argv) > 2 else 3333
while True:
    try:
        with socket.create_connection((host, port), timeout=5) as s:
            print(f"--- connected to {host}:{port}", flush=True)
            s.settimeout(None)
            # TCP keepalive notices a board that reset (it answers the probes with RST)
            # without dropping a healthy but quiet connection
            s.setsockopt(socket.SOL_SOCKET, socket.SO_KEEPALIVE, 1)
            if hasattr(socket, "TCP_KEEPIDLE"):
                s.setsockopt(socket.IPPROTO_TCP, socket.TCP_KEEPIDLE, 5)
                s.setsockopt(socket.IPPROTO_TCP, socket.TCP_KEEPINTVL, 2)
                s.setsockopt(socket.IPPROTO_TCP, socket.TCP_KEEPCNT, 3)
            while True:
                data = s.recv(4096)
                if not data:
                    break
                sys.stdout.write(data.decode(errors="replace"))
                sys.stdout.flush()
    except OSError:
        pass
    time.sleep(1)
