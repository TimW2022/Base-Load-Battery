#!/usr/bin/env python3
"""
glb_to_influx.py — Tail /var/log/glb-udp-remote.log and write GLB metrics to InfluxDB 2.x
Seeks to EOF on start (only new lines). Handles log rotation automatically.
"""

import os
import re
import sys
import time
import datetime
import urllib.request
import urllib.error
import urllib.parse

# ── Configuration ──────────────────────────────────────────────────────────────
LOG_FILE      = "/var/log/glb-udp-remote.log"
INFLUX_URL    = "http://localhost:8086"
INFLUX_ORG    = ">>>> enter your org name here <<<<"
INFLUX_BUCKET = "SensorsAndControl" <<< also your own bucket name here >>>
INFLUX_TOKEN  = ">>>> enter your secret token here <<<<"
MEASUREMENT   = "GL_Battery"
MEASUREMENT_ENERGY = "GL_EnergyMeter"

POLL_INTERVAL = 0.5          # seconds between reads when no new data
BATCH_SIZE    = 10           # max lines buffered before flush
BATCH_TIMEOUT = 2.0          # seconds before force-flush of partial batch
RETRY_BACKOFF = (1, 2, 5, 10, 30)  # retry delays in seconds on HTTP error
# ───────────────────────────────────────────────────────────────────────────────

# format_v1, created 2026-07-18, Matches lines like:
# Jul 18 19:51:57 GL-Battery GLB: [DEBUG] HB-Up: 1243.3 min , CPU-Load: 7.7% (13041) , Status Op/Bat: initializing/Normal Operation , SoC: 82.3% (39.9V)
_RE_GLB = re.compile(
    r'^(?P<ts>\w{3}\s+\d{1,2}\s+\d{2}:\d{2}:\d{2})\s+'
    r'(?P<host>\S+)\s+GLB:\s+\[(?P<level>\w+)\]\s+'
    r'HB-Up:\s+(?P<hb_up>[\d.]+)\s+min\s*,\s*'
    r'CPU-Load:\s+(?P<cpu_pct>[\d.]+)%\s+\((?P<cpu_raw>\d+)\)\s*,\s*'
    r'Status Op/Bat:\s+(?P<status_op>[^/]+)/(?P<status_bat>[^,]+)\s*,\s*'
    r'SoC:\s+(?P<soc_pct>[\d.]+)%\s+\((?P<voltage>[\d.]+)V\)'
)

# format_v2, created 2026-07-19, Matches lines like:
# Jul 19 16:41:24 GL-Battery GLB: [DEBUG] HB up=235s cpu=7.1% loops=14153 heap=24648 opmode=deactivated battstat=normal volt=40.2V soc_v=84.7% soc_c=84.7% trig_m=0 trig_t=0 trig_r=0
_RE_GLB_V2 = re.compile(
    r'^(?P<ts>\w{3}\s+\d{1,2}\s+\d{2}:\d{2}:\d{2})\s+'
    r'(?P<host>\S+)\s+GLB:\s+\[(?P<level>\w+)\]\s+'
    r'HB\s+up=(?P<hb_up>\d+)s\s+'
    r'cpu=(?P<cpu_pct>[\d.]+)%\s+'
    r'loops=(?P<loops>\d+)\s+'
    r'heap=(?P<heap>\d+)\s+'
    r'opmode=(?P<opmode>\S+)\s+'
    r'battstat=(?P<battstat>\S+)\s+'
    r'volt=(?P<volt>[\d.]+)V\s+'
    r'soc_v=(?P<soc_v>[\d.]+)%\s+'
    r'soc_c=(?P<soc_c>[\d.]+)%\s+'
    r'trig_m=(?P<trig_m>\d+)\s+'
    r'trig_t=(?P<trig_t>\d+)\s+'
    r'trig_r=(?P<trig_r>\d+)'
)

# format_energymeter, created 2026-07-29, Matches lines like:
# Jul 29 09:56:14 GLB-2026-Live GLB: [INFO] EnergyMeter: grid=843.3 inverter=235.3 charger=1073.2 guidance=227
# Values may be negative (e.g. grid=-113.2 when exporting to grid during standby).
# Updated 2026-08-02: added optional trailing 'fails=' field.
_RE_ENERGYMETER = re.compile(
    r'^(?P<ts>\w{3}\s+\d{1,2}\s+\d{2}:\d{2}:\d{2})\s+'
    r'(?P<host>\S+)\s+GLB:\s+\[(?P<level>\w+)\]\s+'
    r'EnergyMeter:\s+'
    r'grid=(?P<grid>-?[\d.]+)\s+'
    r'inverter=(?P<inverter>-?[\d.]+)\s+'
    r'charger=(?P<charger>-?[\d.]+)\s+'
    r'guidance=(?P<guidance>-?[\d.]+)'
    r'(?:\s+fails=(?P<fails>-?\d+))?'
)


_WRITE_URL = (
    f"{INFLUX_URL}/api/v2/write"
    f"?org={urllib.parse.quote(INFLUX_ORG)}"
    f"&bucket={urllib.parse.quote(INFLUX_BUCKET)}"
    f"&precision=ns"
)
_HEADERS = {
    "Authorization": f"Token {INFLUX_TOKEN}",
    "Content-Type":  "text/plain; charset=utf-8",
}


def _lp_escape_tag(value):
    """Escape tag value for InfluxDB line protocol (spaces, commas, equals)."""
    return value.strip().replace(",", r"\,").replace("=", r"\=").replace(" ", r"\ ")


def parse_line(line):
    """
    Parse a single log line.
    Returns an InfluxDB line-protocol string, or None if the line doesn't match.
    Add additional parsers here as new message types are needed.
    """
    return (
        _parse_energymeter(line)
        or _parse_glb_debug_v2(line)
        or _parse_glb_debug(line)
    )


def _parse_energymeter(line):
    """Parser for [INFO] EnergyMeter lines."""
    m = _RE_ENERGYMETER.match(line.strip())
    if not m:
        return None

    year = datetime.datetime.now().year
    try:
        ts = datetime.datetime.strptime(f"{year} {m['ts']}", "%Y %b %d %H:%M:%S")
        if ts > datetime.datetime.now() + datetime.timedelta(hours=1):
            ts = ts.replace(year=year - 1)
        ns = int(ts.timestamp() * 1_000_000_000)
    except ValueError:
        ns = time.time_ns()

    tags = (
        f"host={_lp_escape_tag(m['host'])},"
        f"level={_lp_escape_tag(m['level'])}"
    )
    fields = (
        f"grid_w={float(m['grid'])},"
        f"inverter_w={float(m['inverter'])},"
        f"charger_w={float(m['charger'])},"
        f"guidance_w={float(m['guidance'])}"
    )
    if m['fails'] is not None:
        fields += f",fails={int(m['fails'])}i"
    return f"{MEASUREMENT_ENERGY},{tags} {fields} {ns}"


def _parse_glb_debug_v2(line):
    """Parser for format_v2 [DEBUG] HB heartbeat lines."""
    m = _RE_GLB_V2.match(line.strip())
    if not m:
        return None

    year = datetime.datetime.now().year
    try:
        ts = datetime.datetime.strptime(f"{year} {m['ts']}", "%Y %b %d %H:%M:%S")
        if ts > datetime.datetime.now() + datetime.timedelta(hours=1):
            ts = ts.replace(year=year - 1)
        ns = int(ts.timestamp() * 1_000_000_000)
    except ValueError:
        ns = time.time_ns()

    tags = (
        f"host={_lp_escape_tag(m['host'])},"
        f"level={_lp_escape_tag(m['level'])},"
        f"opmode={_lp_escape_tag(m['opmode'])},"
        f"battstat={_lp_escape_tag(m['battstat'])}"
    )
    fields = (
        f"hb_up_s={int(m['hb_up'])}i,"
        f"cpu_pct={float(m['cpu_pct'])},"
        f"loops={int(m['loops'])}i,"
        f"heap={int(m['heap'])}i,"
        f'opmode="{m["opmode"]}",'
        f'battstat="{m["battstat"]}",'
        f"volt_v={float(m['volt'])},"
        f"soc_v_pct={float(m['soc_v'])},"
        f"soc_c_pct={float(m['soc_c'])},"
        f"trig_m={int(m['trig_m'])}i,"
        f"trig_t={int(m['trig_t'])}i,"
        f"trig_r={int(m['trig_r'])}i"
    )
    return f"{MEASUREMENT},{tags} {fields} {ns}"


def _parse_glb_debug(line):
    """Parser for format_v1 [DEBUG] HB-Up heartbeat lines."""
    m = _RE_GLB.match(line.strip())
    if not m:
        return None

    # Parse timestamp — syslog format has no year, assume current year
    year = datetime.datetime.now().year
    try:
        ts = datetime.datetime.strptime(f"{year} {m['ts']}", "%Y %b %d %H:%M:%S")
        # Guard against Dec→Jan year rollover: if parsed ts is in the future, use previous year
        if ts > datetime.datetime.now() + datetime.timedelta(hours=1):
            ts = ts.replace(year=year - 1)
        ns = int(ts.timestamp() * 1_000_000_000)
    except ValueError:
        ns = time.time_ns()

    tags = (
        f"host={_lp_escape_tag(m['host'])},"
        f"level={_lp_escape_tag(m['level'])},"
        f"status_op={_lp_escape_tag(m['status_op'])},"
        f"status_bat={_lp_escape_tag(m['status_bat'])}"
    )
    fields = (
        f"hb_up_min={float(m['hb_up'])},"
        f"cpu_load_pct={float(m['cpu_pct'])},"
        f"cpu_load_raw={int(m['cpu_raw'])}i,"
        f"soc_pct={float(m['soc_pct'])},"
        f"voltage_v={float(m['voltage'])}"
    )
    return f"{MEASUREMENT},{tags} {fields} {ns}"


def write_batch(lines):
    """
    POST line-protocol lines to InfluxDB.
    Retries with backoff on transient errors.
    Returns True on success, False after all retries are exhausted.
    """
    payload = "\n".join(lines).encode("utf-8")
    for attempt in range(len(RETRY_BACKOFF) + 1):
        if attempt > 0:
            time.sleep(RETRY_BACKOFF[attempt - 1])
        try:
            req = urllib.request.Request(
                _WRITE_URL, data=payload, headers=_HEADERS, method="POST"
            )
            with urllib.request.urlopen(req, timeout=10) as resp:
                if resp.status in (200, 204):
                    return True
        except urllib.error.HTTPError as e:
            body = e.read().decode(errors="replace")
            print(f"[ERROR] HTTP {e.code}: {body[:300]}", file=sys.stderr, flush=True)
            if e.code in (400, 413):  # bad request or payload too large — do not retry
                return False
        except (urllib.error.URLError, OSError) as e:
            print(
                f"[ERROR] Connection failed (attempt {attempt + 1}/{len(RETRY_BACKOFF) + 1}): {e}",
                file=sys.stderr, flush=True,
            )
    print(f"[WARN] Dropping {len(lines)} point(s) — all retries exhausted.", file=sys.stderr, flush=True)
    return False


def tail_forever():
    inode = None
    fh = None
    batch = []
    last_flush = time.monotonic()

    def open_log():
        nonlocal inode, fh
        if fh:
            try:
                fh.close()
            except OSError:
                pass
        fh = open(LOG_FILE, "r", encoding="utf-8", errors="replace")
        fh.seek(0, 2)  # Seek to end-of-file — only new lines will be processed
        inode = os.stat(LOG_FILE).st_ino
        print(f"[INFO] Watching {LOG_FILE} (inode {inode})", file=sys.stderr, flush=True)
        return fh

    fh = open_log()

    while True:
        # Detect log rotation by comparing inodes
        try:
            if os.stat(LOG_FILE).st_ino != inode:
                print("[INFO] Log rotation detected — reopening file.", file=sys.stderr, flush=True)
                fh = open_log()
        except FileNotFoundError:
            print("[WARN] Log file missing — retrying in 10s...", file=sys.stderr, flush=True)
            time.sleep(10)
            continue

        line = fh.readline()
        if line:
            lp = parse_line(line)
            if lp:
                batch.append(lp)

        now = time.monotonic()
        if batch and (len(batch) >= BATCH_SIZE or (now - last_flush) >= BATCH_TIMEOUT):
            write_batch(batch)
            batch.clear()
            last_flush = now

        if not line:
            time.sleep(POLL_INTERVAL)


if __name__ == "__main__":
    print("[INFO] glb_to_influx.py started", file=sys.stderr, flush=True)
    try:
        tail_forever()
    except KeyboardInterrupt:
        print("[INFO] Stopped by user.", file=sys.stderr)
        sys.exit(0)
