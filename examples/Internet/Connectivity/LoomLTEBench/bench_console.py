"""Run Loom LTE bench cases over USB serial and record a timestamped transcript."""

import argparse
from dataclasses import dataclass, field
from datetime import datetime, timezone
import errno
import hashlib
import importlib
import os
from pathlib import Path
import re
import sys
import tempfile
import time
from urllib.request import urlretrieve


PUBLISH_KINDS = ("metadata", "single", "batch")
EXHAUST = tuple(f"exhaust-{kind}" for kind in PUBLISH_KINDS)
TENTH = tuple(f"tenth-{kind}" for kind in PUBLISH_KINDS)
RETRY10 = tuple(f"retry10-{kind}" for kind in PUBLISH_KINDS)
MATRIX = ("status", *PUBLISH_KINDS, "registration", "packet", "broker", "broker-lte-exhaust",
          *EXHAUST, "brownout", *TENTH, *RETRY10)
CASES = ("all", "matrix", *MATRIX)
RTC_FIELDS = {"Year": "%Y", "Month": "%m", "Day": "%d", "Hour": "%H",
              "Minute": "%M", "Second": "%S"}
HEALTHY = (1, 1, 1)
# SAMD21 PM.RCAUSE WDT bit. The sketch prints the register in hexadecimal.
WATCHDOG_RESET = 1 << 5
PYSERIAL_WHEEL = "pyserial-3.5-py2.py3-none-any.whl"
PYSERIAL_URL = ("https://files.pythonhosted.org/packages/07/bc/"
                "587a445451b253b285629263eb51c2d8e9bcea4fc97826266d186f96f558/" + PYSERIAL_WHEEL)
PYSERIAL_SHA256 = "c4451db6ba391ca6ca299fb3ec7bae67a5c55dde170964c7a14ceefec02f2cf0"


@dataclass
class Result:
    ok: bool
    lines: list[str] = field(default_factory=list)

    def count(self, fragment):
        return sum(fragment in line for line in self.lines)

    def health(self, phase):
        prefix = f"BENCH HEALTH {phase} "
        for line in reversed(self.lines):
            if line.startswith(prefix):
                return tuple(map(int, line[len(prefix):].split()))
        return None

    def attempts(self):
        return [tuple(map(int, line.split()[2:])) for line in self.lines
                if line.startswith("BENCH ATTEMPT ")]


class Console:
    def __init__(self, connection, log, timeout):
        self.connection = connection
        self.log = log
        self.timeout = timeout
        self.pending = bytearray()

    def record(self, line):
        stamp = datetime.now().astimezone().isoformat(timespec="milliseconds")
        print(f"{stamp} {line}", flush=True)
        print(f"{stamp} {line}", file=self.log, flush=True)

    def send(self, command):
        self.record(f"HOST > {command}")
        self.connection.write((command + "\n").encode("ascii"))

    def read(self):
        chunk = self.connection.read_until()
        if not chunk:
            return None
        self.pending.extend(chunk)
        if not chunk.endswith(b"\n"):
            return None
        line = self.pending.decode("utf-8", errors="replace").strip()
        self.pending.clear()
        self.record(line)
        return line

    def sync(self):
        deadline = time.monotonic() + 25
        next_ping = 0
        while time.monotonic() < deadline:
            if time.monotonic() >= next_ping:
                self.send("ping")
                next_ping = time.monotonic() + 2
            line = self.read()
            if line and line.startswith("BENCH PONG 2 "):
                self.record(f"HOST Firmware {line.removeprefix('BENCH PONG 2 ')}")
                return
            if line == "BENCH PONG" or (line and line.startswith("BENCH PONG ")):
                raise RuntimeError("Bench protocol mismatch. Compile and upload the current bench sketch.")
        raise TimeoutError("No BENCH PONG. Check the selected port and flashed firmware.")

    def command(self, command):
        name = command.split()[0]
        started = False
        lines = []
        utc = datetime.now(timezone.utc)
        self.send(command)
        deadline = time.monotonic() + self.timeout
        while time.monotonic() < deadline:
            line = self.read()
            if line is None:
                continue
            if line == f"BENCH BEGIN {name}":
                started = True
            if line.startswith("BENCH BOOT"):
                raise RuntimeError(f"SAMD rebooted while running {command}. Reset marker: {line}")
            if not started:
                continue
            lines.append(line)
            match = re.search(r"Enter the (Year|Month|Day|Hour|Minute|Second) \(", line)
            if name == "init" and match:
                self.send(utc.strftime(RTC_FIELDS[match.group(1)]))
            if name == "registration" and "LTE dropped registration. Attempting reconnect" in line:
                self.record("HOST Restore the RF path now.")
            if name == "packet-fixture" and "LTE lost data packet connection. Attempting to restore" in line:
                self.record("HOST Allow the packet context to reconnect now.")
            prefix = f"BENCH DONE {name} "
            if line in (prefix + "0", prefix + "1"):
                return Result(line.endswith("1"), lines)
        raise TimeoutError(f"No completion marker for {command} in {self.timeout} seconds")


def publish_verdict(result, forced, success):
    trials = forced + int(success)
    expected = [(number, int(number <= forced)) for number in range(1, trials + 1)]
    ack = result.count("BENCH ACK")
    final_marker = f"BENCH ATTEMPT {trials} 0"
    wire = result.count("BENCH WIRE")
    got_ack_on_last_attempt = (final_marker in result.lines and "BENCH WIRE" in result.lines
                               and "BENCH ACK" in result.lines and result.lines.index(final_marker)
                               < result.lines.index("BENCH WIRE") < result.lines.index("BENCH ACK"))
    ok = (result.attempts() == expected and result.ok == success and ack == int(success)
          and wire == int(success) and (not success or got_ack_on_last_attempt))
    return ok, (f"attempts={len(result.attempts())}/{trials}, forced={forced}, wire={wire}, "
                f"ACKs={ack}, returned={int(result.ok)}")


def broker_verdict(result):
    attempts = result.count("Attempting to connect to broker:")
    failures = result.count("Failed to connect to broker:")
    limit = result.count("MQTT Retry limit exceeded!")
    ok = (not result.ok and attempts == failures == 11 and limit == 1
          and result.health("before") == result.health("after") == HEALTHY)
    return ok, f"broker attempts={attempts}, failures={failures}, limit markers={limit}"


def broker_lte_verdict(result):
    attempts = [int(match[1]) for line in result.lines
                if (match := re.search(r"Reconnect attempt #(\d+)$", line))]
    failed = result.count("BENCH LTE RECOVERY FAILED")
    shutdown = result.count("BENCH LTE POWER-DOWN REQUESTED")
    disabled = "BENCH MODULES 0 0" in result.lines
    broker_attempts = result.count("Attempting to connect to broker:")
    ok = (not result.ok and attempts == list(range(1, 11)) and failed == 10 and shutdown == 1
          and disabled and broker_attempts == 0 and result.health("fault") == (1, 1, 0)
          and result.health("before") == result.health("after") == HEALTHY)
    return ok, (f"LTE recovery attempts={attempts}, injected failures={failed}, power-down requests={shutdown}, "
                f"modules disabled={disabled}, broker attempts={broker_attempts}")


def brownout_verdict(result, confirmed):
    loss = result.health("fault")
    split = next((i for i, line in enumerate(result.lines) if line.startswith("BENCH HEALTH fault ")), 0)
    original, probe = result.lines[:split], result.lines[split:]
    ok = (confirmed and loss is not None and "BENCH WIRE" in original
          and "BENCH ACK" not in original and "BENCH WIRE" in probe and probe.count("BENCH ACK") == 1
          and result.health("after") == HEALTHY and result.ok
          and "BENCH BROWNOUT original=0 probe=1" in probe)
    return ok, f"rail trace confirmed={confirmed}, observed={loss}, probe ACKs={probe.count('BENCH ACK')}"


def run_case(console, case, external_packet_fixture=False):
    if case == "status":
        return console.command("status").ok, "modem responsiveness, registration and packet connection"
    if case == "registration":
        input("Apply RF attenuation and press Enter. Keep it in place until the restore marker. ")
        result = console.command(case)
        loss = result.health("fault")
        published, detail = publish_verdict(result, 0, True)
        entered_recovery = result.count("LTE dropped registration. Attempting reconnect") >= 1
        if not entered_recovery:
            input("Restore the RF path before continuing, then press Enter. ")
        recovered = (published and loss is not None and loss[:2] == (1, 0)
                     and entered_recovery and result.health("after") == HEALTHY)
        return recovered, f"observed={loss}, recovered={result.health('after')} | {detail}"
    if case == "packet":
        if external_packet_fixture:
            input("Deactivate packet data on the network fixture and press Enter. Keep registration active. ")
        result = console.command("packet-fixture" if external_packet_fixture else case)
        loss = result.health("fault")
        published, detail = publish_verdict(result, 0, True)
        entered_recovery = result.count("LTE lost data packet connection. Attempting to restore") >= 1
        if external_packet_fixture and not entered_recovery:
            input("Allow the packet context to reconnect before continuing, then press Enter. ")
        recovered = (published and loss == (1, 1, 0) and entered_recovery and result.health("after") == HEALTHY)
        return recovered, f"observed={loss}, recovered={result.health('after')} | {detail}"
    if case == "broker":
        return broker_verdict(console.command(case))
    if case == "broker-lte-exhaust":
        return broker_lte_verdict(console.command(case))
    if case == "brownout":
        input("Arm the LTE supply dip on the GPIO rising edge, then press Enter. ")
        result = console.command(case)
        confirmed = input("Did the trace show the LTE rail dip overlapping the original PUBLISH transmission? [y/N] ")
        return brownout_verdict(result, confirmed.strip().lower() == "y")
    if case in PUBLISH_KINDS:
        return publish_verdict(console.command(case), 0, True)

    variant, kind = case.split("-", 1)
    forced = {"exhaust": 11, "tenth": 9, "retry10": 10}[variant]
    result = console.command(f"{kind} {forced}")
    return publish_verdict(result, forced, variant != "exhaust")


def case_sequence(requested):
    return [case for item in requested for case in (MATRIX if item in ("all", "matrix") else (item,))]


def choose_cases():
    choices = ("all", *MATRIX)
    for index, case in enumerate(choices, 1):
        print(f"{index}. {'Run all tests in sequence' if case == 'all' else case}")
    while True:
        selected = input("Choose test numbers in run order (e.g. 2 4), or press Enter for all: ").split()
        if not selected or selected == ["all"]:
            return ["all"]
        if all(number.isascii() and number.isdecimal() and 1 <= int(number) <= len(choices)
               for number in selected):
            return [choices[int(number) - 1] for number in selected]
        print("Enter the numbers shown in the menu.")


def load_serial(profile_root):
    dependencies = profile_root / "console-deps"
    if (dependencies / "serial/__init__.py").is_file():
        sys.path.insert(0, str(dependencies))
    try:
        from serial import Serial
        return Serial
    except ImportError:
        pass

    wheel = dependencies / PYSERIAL_WHEEL
    dependencies.mkdir(parents=True, exist_ok=True)
    if not wheel.is_file() or hashlib.sha256(wheel.read_bytes()).hexdigest() != PYSERIAL_SHA256:
        print("Installing PySerial 3.5 for the LTE console…", flush=True)
        with tempfile.TemporaryDirectory(dir=dependencies) as temporary:
            download = Path(temporary) / wheel.name
            urlretrieve(PYSERIAL_URL, download)
            if hashlib.sha256(download.read_bytes()).hexdigest() != PYSERIAL_SHA256:
                raise ValueError("PySerial download checksum mismatch")
            download.replace(wheel)

    # PySerial is a pure-Python wheel. Load it directly from the private cache.
    sys.path.insert(0, str(wheel))
    sys.modules.pop("serial", None)
    importlib.invalidate_caches()
    from serial import Serial
    return Serial


def watch_resets(Serial, port, log):
    """Read boot markers and reopen the same device path after USB disconnects."""
    console = Console(None, log, 0)
    waiting = False
    while True:
        try:
            with Serial(port, 115200, timeout=0.25) as connection:
                console.connection = connection
                console.pending.clear()
                console.record(f"HOST Watching {port} for Feather resets")
                waiting = False
                while True:
                    line = console.read()
                    match = re.fullmatch(r"BENCH BOOT reset=([0-9a-fA-F]{1,2})", line or "")
                    if match:
                        cause = int(match[1], 16)
                        event = "WATCHDOG RESET" if cause & WATCHDOG_RESET else "RESET"
                        console.record(f"HOST {event} cause=0x{cause:02X}")
        except OSError as error:
            if error.errno in (errno.EACCES, errno.EPERM):
                raise
            if not waiting:
                console.record(f"HOST Serial unavailable. Waiting for {port}: {error}")
                waiting = True
            time.sleep(1)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    port_example = "COM5" if os.name == "nt" else "/dev/ttyACM0"
    parser.add_argument("port", nargs="?", help=f"Serial port such as {port_example}")
    parser.add_argument("cases", metavar="CASE", nargs="*", help="Tests in run order, or 'all'")
    parser.add_argument("--list", action="store_true", help="List tests in run-all order and exit")
    parser.add_argument("--check-dependencies", action="store_true", help="Check or install PySerial and exit")
    parser.add_argument("--watchdog", action="store_true",
                        help="Monitor Feather reset causes and reconnect after USB drops")
    parser.add_argument("--external-packet-fixture", action="store_true",
                        help="Use a network-controlled packet-data drop instead of the modem AT command")
    parser.add_argument("--timeout", type=int, default=900, help="Seconds allowed per sketch command")
    parser.add_argument("--log", type=Path,
                        default=Path(f"loom-lte-{datetime.now():%Y%m%d-%H%M%S}.log"))
    options = parser.parse_args()
    if options.list:
        print(*MATRIX, sep="\n")
        return 0
    if options.watchdog and options.cases:
        parser.error("--watchdog monitors the board without running test cases")
    for case in options.cases:
        if case not in CASES:
            parser.error(f"Unknown test {case!r}. Use --list for available tests.")
    if options.timeout < 1:
        parser.error("--timeout must be positive")
    local_data = Path(os.environ.get("LOCALAPPDATA", Path.home()))
    profile_root = Path(os.environ.get("LOOM_PROFILE_HOME", local_data / "LoomProfiles"))
    try:
        Serial = load_serial(profile_root)
    except (ImportError, OSError, ValueError) as error:
        parser.error(f"PySerial setup failed. Check your connection or install PySerial for {sys.executable}. {error}")
    if options.check_dependencies:
        print("PySerial is ready.")
        return 0

    port = options.port
    if not port:
        from serial.tools.list_ports import comports
        for entry in sorted(comports()):
            print(f"{entry.device}  {entry.description}")
        port = input(f"Feather serial port (e.g. {port_example}): ").strip()
    if not port:
        parser.error("A serial port is required")
    if options.watchdog:
        with options.log.open("x", encoding="utf-8") as log:
            try:
                watch_resets(Serial, port, log)
            except KeyboardInterrupt:
                return 130
        return 0
    sequence = case_sequence(options.cases or choose_cases())
    with options.log.open("x", encoding="utf-8") as log, Serial(
            port, 115200, timeout=0.25, write_timeout=5) as connection:
        console = Console(connection, log, options.timeout)
        try:
            console.record(f"HOST Planned sequence {' '.join(sequence)}")
            console.sync()
            initial = console.command("init")
            if not initial.ok or initial.health("after") != HEALTHY:
                raise RuntimeError("Initial LTE registration and packet connection did not pass")

            passed = True
            for case in sequence:
                if case not in ("status", *PUBLISH_KINDS):
                    # Recover the bench independently if a preceding fault left it offline.
                    baseline, detail = publish_verdict(console.command("single"), 0, True)
                    if not baseline and console.command("init").ok:
                        baseline, detail = publish_verdict(console.command("single"), 0, True)
                    if not baseline:
                        console.record(f"INCONCLUSIVE {case} | normal MQTT baseline failed | {detail}")
                        passed = False
                        continue
                ok, detail = run_case(console, case, options.external_packet_fixture)
                console.record(f"{'PASS' if ok else 'FAIL'} {case} | {detail}")
                passed = passed and ok
            return 0 if passed else 1
        except (OSError, RuntimeError, ValueError) as error:
            console.record(f"STOP | {error}")
            return 2


if __name__ == "__main__":
    try:
        sys.exit(main())
    except OSError as error:
        sys.exit(str(error))
