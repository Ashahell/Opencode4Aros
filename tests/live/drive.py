"""drive.py - server-side activity for the oclive soak.

  python3 -I tests/live/drive.py BASE PASSWORD SECONDS

Repeats bursts of session work, then pauses so oclive can check its store against the
server: create a session, rename it a few times, add a synthetic inbox message (resume
false, so no model runs), and delete the oldest session once more than KEEP exist. Only
sessions this driver made are touched. A request with no answer counts as an error and the
run goes on. Prints a line every hour and a summary line at the end."""
import base64, json, os, sys, time, urllib.request, urllib.error

KEEP = 6
PAUSE = float(os.environ.get("DRIVE_PAUSE", "4.0"))


def main():
    base, pw, secs = sys.argv[1], sys.argv[2], float(sys.argv[3])
    auth = "Basic " + base64.b64encode(f"opencode:{pw}".encode()).decode()

    def call(method, path, body=None):
        data = json.dumps(body).encode() if body is not None else None
        rq = urllib.request.Request(base + path, data=data, method=method)
        rq.add_header("authorization", auth)
        rq.add_header("accept", "application/json")
        if data is not None:
            rq.add_header("content-type", "application/json")
        try:
            with urllib.request.urlopen(rq, timeout=30) as r:
                raw = r.read()
                return r.status, json.loads(raw) if raw else None
        except urllib.error.HTTPError as e:
            return e.code, None
        except (urllib.error.URLError, OSError):
            return 0, None              # no answer (refused, reset, timeout): counts as an error

    mine, n, errors, ops = [], 0, 0, 0
    t0 = time.time()
    end = t0 + secs
    report = t0 + 3600
    while time.time() < end - PAUSE:
        n += 1
        st, b = call("POST", "/api/session", {"title": f"soak {n}"})
        ops += 1
        if st != 200:
            errors += 1
            time.sleep(PAUSE)
            continue
        sid = b["data"]["id"]
        mine.append(sid)
        for k in range(3):
            st, _ = call("PATCH", f"/api/session/{sid}", {"title": f"soak {n}.{k}"})
            ops += 1
            errors += st not in (200, 204)
        st, _ = call("POST", f"/api/session/{sid}/synthetic", {"text": f"note {n}", "resume": False})
        ops += 1
        errors += st not in (200, 204)
        while len(mine) > KEEP:
            st, _ = call("DELETE", f"/api/session/{mine.pop(0)}")
            ops += 1
            errors += st not in (200, 204)
        time.sleep(PAUSE)
        if time.time() >= report:       # an hourly line for long soaks
            report += 3600
            print(f"drive: t={time.time() - t0:.0f}s {n} bursts, {ops} operations, {errors} errors", flush=True)
    for sid in mine:
        call("DELETE", f"/api/session/{sid}")
    print(f"drive: {n} bursts, {ops} operations, {errors} errors")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
