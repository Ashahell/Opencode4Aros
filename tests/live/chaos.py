"""chaos.py - a TCP proxy that breaks connections, for the reconnect-storm test (Phase 7).

  python3 -I tests/live/chaos.py LISTEN_HOST:PORT TARGET_HOST:PORT SECONDS [CALM]

Forwards every connection to TARGET. Every 4-12 s (seeded, so runs repeat) it does one of:
  drop    close every open connection at once (the client sees a reset or EOF)
  outage  drop, then refuse new connections for 2-6 s (accept and close at once)
  stall   stop forwarding on every connection for 3-8 s, then go on
Chaos stops CALM seconds (default 30) before the end so the client can settle; the proxy
keeps forwarding until SECONDS. Prints one line per action and a summary at the end."""
import random, selectors, socket, sys, time


def addr(s):
    h, p = s.rsplit(":", 1)
    return h, int(p)


def main():
    lh, tg, secs = addr(sys.argv[1]), addr(sys.argv[2]), float(sys.argv[3])
    calm = float(sys.argv[4]) if len(sys.argv) > 4 else 30.0
    rnd = random.Random(7)
    ls = socket.socket()
    ls.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    ls.bind(lh)
    ls.listen(64)
    ls.setblocking(False)
    sel = selectors.DefaultSelector()
    sel.register(ls, selectors.EVENT_READ, None)
    pairs = {}  # sock -> peer
    t0 = time.monotonic()
    end, chaos_end = t0 + secs, t0 + secs - calm
    next_act = t0 + rnd.uniform(4, 12)
    refuse_until = stall_until = 0.0
    n = {"conns": 0, "drop": 0, "outage": 0, "stall": 0, "refused": 0, "cut": 0}

    def close(s):
        p = pairs.pop(s, None)
        for x in (s, p):
            if x is None:
                continue
            pairs.pop(x, None)
            try:
                sel.unregister(x)
            except (KeyError, ValueError):
                pass
            try:
                x.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, b"\x01\x00\x00\x00\x00\x00\x00\x00")
            except OSError:
                pass
            x.close()

    def drop_all():
        socks = list(pairs)
        n["cut"] += len(socks) // 2
        for s in socks:
            if s in pairs:
                close(s)

    print(f"chaos {sys.argv[1]} -> {sys.argv[2]} for {secs:.0f} s, calm last {calm:.0f} s", flush=True)
    while True:
        now = time.monotonic()
        if now >= end:
            break
        if now >= next_act and now < chaos_end:
            act = rnd.choice(["drop", "drop", "outage", "stall"])
            n[act] += 1
            if act in ("drop", "outage"):
                k = len(pairs) // 2
                drop_all()
                if act == "outage":
                    refuse_until = now + rnd.uniform(2, 6)
                print(f"  t={now - t0:.1f} {act} ({k} connections)", flush=True)
            else:
                stall_until = now + rnd.uniform(3, 8)
                print(f"  t={now - t0:.1f} stall {stall_until - now:.1f} s", flush=True)
            next_act = now + rnd.uniform(4, 12)
        stalled = now < stall_until
        for key, _ in sel.select(timeout=0.2):
            s = key.fileobj
            if s is ls:
                try:
                    c, _ = ls.accept()
                except OSError:
                    continue
                if now < refuse_until:
                    n["refused"] += 1
                    c.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, b"\x01\x00\x00\x00\x00\x00\x00\x00")
                    c.close()
                    continue
                try:
                    u = socket.create_connection(tg, timeout=5)
                except OSError:
                    c.close()
                    continue
                c.setblocking(False)
                u.setblocking(False)
                pairs[c], pairs[u] = u, c
                sel.register(c, selectors.EVENT_READ, None)
                sel.register(u, selectors.EVENT_READ, None)
                n["conns"] += 1
                continue
            if stalled or s not in pairs:
                continue
            try:
                d = s.recv(65536)
            except (BlockingIOError, InterruptedError):
                continue
            except OSError:
                d = b""
            if not d:
                close(s)
                continue
            try:
                pairs[s].setblocking(True)
                pairs[s].sendall(d)
                pairs[s].setblocking(False)
            except OSError:
                close(s)
        if stalled:
            time.sleep(0.05)
    drop_all()
    print("chaos: conns={conns} drops={drop} outages={outage} stalls={stall} refused={refused} cut={cut}".format(**n), flush=True)


if __name__ == "__main__":
    main()
