"""Select a Loom Arduino CLI profile and build the LTE bench example."""

import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from urllib.request import urlretrieve
from zipfile import ZipFile


HERE = Path(__file__).resolve().parent
LOOM = HERE.parents[1]
LOCAL_DATA = Path(os.environ.get("LOCALAPPDATA", Path.home() / "AppData/Local"))
ARDUINO15 = next((parent for parent in LOOM.parents if parent.name.casefold() == "arduino15"),
                 LOCAL_DATA / "Arduino15")
LOCAL_APP_DATA = ARDUINO15.parent
PLATFORM49 = ARDUINO15 / "packages/loom4/hardware/samd/4.9"
ROOT = Path(os.environ.get("LOOM_PROFILE_HOME", LOCAL_APP_DATA / "LoomProfiles")).resolve()
SKETCHBOOK = Path(os.environ.get("LOOM_SKETCHBOOK", Path.home() / "Documents" / "Arduino"))
CLI = os.environ.get("ARDUINO_CLI") or shutil.which("arduino-cli") or str(
    LOCAL_APP_DATA / "Programs/Arduino IDE/resources/app/lib/backend/resources/arduino-cli.exe"
)
FQBN = "loom4:samd:adafruit_feather_m0"
EXACT = "release/4.8-restore-allFeats-LTEStability"
CANDIDATE = "release/4.8-restore-LTEStability"
CANDIDATE_COMMIT = "e43ec343441e390f6c9ad8be6fc9229e7e69ea95"
CANDIDATE_PROFILE = "4.8-candidate"
PROFILES = {"4.9": "4.9-joshfixes", "4.8": EXACT, CANDIDATE_PROFILE: CANDIDATE}
BACKPORT = HERE / "patches/4.8-lte-multimodem.patch"
BENCH_HOOKS = HERE / "patches/4.8-bench-hooks.patch"
BENCH_EXAMPLE = Path("examples/Internet/Connectivity/LoomLTEBench")
MQTT_SOURCE = Path("src/Internet/Logging/MQTTComponent")
LTE_SOURCE = Path("src/Internet/Connectivity/Loom_LTE")
LTE_DRIVERS = ("Loom_LTE_SaraR4.cpp", "Loom_LTE_SaraR5.cpp", "Loom_LTE_Sim7090.cpp")
ASSET = "https://github.com/OPEnSLab-OSU/Loom-V4/releases/download/v4.8.0/loom4.zip"
SHA256 = "167ee0566b1eb34f31139923077ae8b6bac3d753d67d8bca55f101c4eed1a7d4"


def git(repo, *args, capture=False):
    return subprocess.run(["git", "-C", str(repo), *args], check=True, text=True,
                          stdout=subprocess.PIPE if capture else None).stdout


def sha256(path):
    with path.open("rb") as archive:
        return hashlib.file_digest(archive, "sha256").hexdigest()


def archive_path(supplied):
    if supplied:
        path = supplied.resolve()
        if sha256(path) != SHA256:
            raise ValueError(f"4.8 archive checksum mismatch for {path}")
        return path

    ROOT.mkdir(parents=True, exist_ok=True)
    path = ROOT / "loom4-v4.8.0.zip"
    if path.is_file() and sha256(path) == SHA256:
        return path
    with tempfile.TemporaryDirectory(dir=ROOT) as temporary:
        download = Path(temporary) / path.name
        print(f"Downloading the official Loom 4.8 package from {ASSET}", flush=True)
        urlretrieve(ASSET, download)
        if sha256(download) != SHA256:
            raise ValueError("Downloaded 4.8 archive checksum mismatch")
        if path.exists():
            raise ValueError(f"The cached archive {path} has a different checksum. Move it aside first.")
        download.rename(path)
    return path


def library(profile):
    if profile == "4.9":
        return PLATFORM49 / "libraries/Loom"
    return ROOT / profile / "data/packages/loom4/hardware/samd/4.8/libraries/Loom"


def tinygsm_version(library_root):
    properties = library_root / "library.properties"
    if properties.is_file():
        return next((line.removeprefix("version=") for line in properties.read_text(encoding="utf-8").splitlines()
                     if line.startswith("version=")), None)
    return None


def verify_tinygsm(library_root):
    headers = ("TinyGsmClientSaraR4.h", "TinyGsmClientSaraR5.h", "TinyGsmClientSIM7080.h")
    if (tinygsm_version(library_root) != "0.12.0"
            or any(not (library_root / "src" / header).is_file() for header in headers)):
        raise ValueError(f"Expected TinyGSM 0.12.0 with the SARA-R4, SARA-R5 and SIM7080 drivers at {library_root}")


def has_lte_backport(repo):
    return all((repo / LTE_SOURCE / driver).is_file() for driver in LTE_DRIVERS)


def has_bench_hooks(repo):
    header = repo / MQTT_SOURCE / "MQTTComponent.h"
    return header.is_file() and "#define LOOM_MQTT_PUBLISH_TEST_HOOKS 1" in header.read_text(encoding="utf-8")


def install_bench_example(repo):
    if not has_bench_hooks(repo):
        mqtt_path = MQTT_SOURCE.as_posix()
        if git(repo, "status", "--porcelain", "--", mqtt_path, capture=True):
            raise ValueError(f"Apply {BENCH_HOOKS.name} to the existing MQTT changes in {repo}")
        git(repo, "apply", "--index", "--whitespace=error", str(BENCH_HOOKS))
        git(repo, "-c", "user.name=Loom profile setup", "-c", "user.email=loom-profile@localhost",
            "-c", "commit.gpgsign=false", "commit", "-m", "Add MQTT publish hooks for the LTE bench example",
            "--", mqtt_path)
    example = repo / BENCH_EXAMPLE
    example.mkdir(parents=True, exist_ok=True)
    for name in ("LoomLTEBench.ino", "bench_settings.h", "bench_console.py",
                 "Run-LTE-Bench.cmd", "Run-LTE-Bench.sh", "README.md"):
        if not (example / name).exists():
            shutil.copy2(LOOM / BENCH_EXAMPLE / name, example / name)


def update_candidate(repo, profile_root):
    """Apply the Loom backport and update the same 4.8 platform's TinyGSM."""
    destination = repo.parent / "TinyGSM"
    upgrade_tinygsm = tinygsm_version(destination) != "0.12.0"
    source = LOOM / "INCLUDE_MOVE_UP/TinyGSM"
    if not source.is_dir():
        source = PLATFORM49 / "libraries/TinyGSM"
    backup = profile_root / "stock-TinyGSM"
    if upgrade_tinygsm:
        verify_tinygsm(source)
        if tinygsm_version(destination) != "0.11.5" or backup.exists():
            raise ValueError(f"Expected the stock TinyGSM 0.11.5 at {destination} before upgrading")
    else:
        verify_tinygsm(destination)
    if not has_lte_backport(repo):
        head = git(repo, "rev-parse", "HEAD", capture=True).strip()
        lte_path = LTE_SOURCE.as_posix()
        if head != CANDIDATE_COMMIT or git(repo, "status", "--porcelain", "--", lte_path, capture=True):
            raise ValueError(f"Apply {BACKPORT.name} to the existing LTE changes in {repo} before preparing again")
        git(repo, "apply", "--index", "--whitespace=error", str(BACKPORT))
        git(repo, "-c", "user.name=Loom profile setup", "-c", "user.email=loom-profile@localhost",
            "-c", "commit.gpgsign=false", "commit", "-m", "Backport SARA-R5 and SIM7090G support",
            "--", lte_path)

    if upgrade_tinygsm:
        with tempfile.TemporaryDirectory(prefix="tinygsm-", dir=profile_root) as temporary:
            staging = Path(temporary) / "TinyGSM"
            shutil.copytree(source, staging, ignore=shutil.ignore_patterns(".git"))
            verify_tinygsm(staging)
            destination.rename(backup)
            try:
                staging.rename(destination)
            except OSError:
                backup.rename(destination)
                raise
    verify_tinygsm(destination)
    install_bench_example(repo)


def verify_profile(profile, *, require_backport=True):
    if profile not in PROFILES:
        raise ValueError(f"Unknown saved profile {profile!r}. Use select to set a valid profile.")
    repo = library(profile)
    if not (repo / "library.properties").is_file() or not (repo / ".git").exists():
        raise ValueError(f"Profile {profile} is unprepared. Run prepare {profile} first.")
    platform = repo.parents[1]
    required = ["platform.txt", "boards.txt"]
    if profile != "4.9":
        required.extend(("libraries/TinyGSM/library.properties", "libraries/ArduinoMqttClient/library.properties"))
    for relative_path in required:
        if not (platform / relative_path).is_file():
            raise ValueError(f"Profile {profile} is missing {platform / relative_path}")
    branch = git(repo, "branch", "--show-current", capture=True).strip()
    commit = git(repo, "rev-parse", "HEAD", capture=True).strip()
    if branch != PROFILES[profile]:
        raise ValueError(f"Profile {profile} expects {PROFILES[profile]}, found {branch or commit}")
    if profile == CANDIDATE_PROFILE:
        git(repo, "merge-base", "--is-ancestor", CANDIDATE_COMMIT, "HEAD")
        if require_backport:
            if not has_lte_backport(repo):
                raise ValueError(f"Run prepare {profile} to update the existing 4.8 LTE library")
            verify_tinygsm(repo.parent / "TinyGSM")
    return f"{profile} | {branch} | {commit[:10]} | {repo}"


def prepare(profile, supplied_archive, remote):
    if profile == "4.9" or (ROOT / profile).exists():
        if profile == CANDIDATE_PROFILE:
            verify_profile(profile, require_backport=False)
            update_candidate(library(profile), ROOT / profile)
        print(verify_profile(profile))
        return

    ROOT.mkdir(parents=True, exist_ok=True)
    branch = PROFILES[profile]
    pinned = profile == CANDIDATE_PROFILE
    with tempfile.TemporaryDirectory(prefix="stage-", dir=ROOT) as temporary:
        stage = Path(temporary) / "profile"
        source = stage / "checkout"
        source.mkdir(parents=True)
        git(source, "init", "--quiet")
        ref = CANDIDATE_COMMIT if pinned else f"refs/heads/{branch}"
        origin = remote
        if not origin:
            # Rebuild the tested commit even after the upstream branch advances.
            local_refs = (ref,) if pinned else (ref, f"refs/remotes/origin/{branch}")
            for local_ref in local_refs:
                check = subprocess.run(["git", "-C", str(LOOM), "cat-file", "-e", f"{local_ref}^{{commit}}"],
                                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                if check.returncode == 0:
                    origin, ref = str(LOOM), local_ref
                    break
        if not origin:
            origin = git(LOOM, "remote", "get-url", "origin", capture=True).strip()
        try:
            git(source, "fetch", "--depth=1", origin, f"{ref}:refs/heads/{branch}")
        except subprocess.CalledProcessError as error:
            raise ValueError(f"Could not fetch {ref} from {origin}. Use --remote for another upstream.") from error
        git(source, "checkout", "--quiet", branch)
        commit = git(source, "rev-parse", "HEAD", capture=True).strip()
        if pinned and commit != CANDIDATE_COMMIT:
            raise ValueError(f"Candidate expected {CANDIDATE_COMMIT}, received {commit}")
        data = stage / "data"
        (stage / "sketchbook").mkdir()
        platform_parent = data / "packages/loom4/hardware/samd"
        platform_parent.mkdir(parents=True)
        with ZipFile(archive_path(supplied_archive)) as archive:
            archive.extractall(platform_parent)
        platform = platform_parent / "4.8"
        (platform_parent / "loom4").rename(platform)
        (platform / "libraries/Loom").rename(stage / "stock-Loom")
        source.rename(platform / "libraries/Loom")
        if profile == CANDIDATE_PROFILE:
            update_candidate(platform / "libraries/Loom", stage)

        for index in ARDUINO15.glob("*_index.json*"):
            shutil.copy2(index, data)
        # Arduino tools and discoveries can be shared. No other hardware or
        # sketchbook libraries are visible to this profile.
        for vendor in ("arduino", "builtin"):
            tools = ARDUINO15 / "packages" / vendor / "tools"
            target = data / "packages" / vendor / "tools"
            target.parent.mkdir()
            if not tools.is_dir():
                raise ValueError(f"Arduino toolchain directory is missing: {tools}")
            subprocess.run(["powershell", "-NoProfile", "-Command",
                            "& { param($link, $source) "
                            "New-Item -ItemType Junction -Path $link -Target $source -ErrorAction Stop | Out-Null }",
                            str(target), str(tools)], check=True)
        stage.rename(ROOT / profile)
    print(verify_profile(profile))


def selected():
    marker = ROOT / "selected.txt"
    return marker.read_text(encoding="ascii").strip() if marker.is_file() else "4.9"


def select(profile):
    details = verify_profile(profile)
    ROOT.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(mode="w", encoding="ascii", dir=ROOT, delete=False) as file:
        file.write(profile + "\n")
    Path(file.name).replace(ROOT / "selected.txt")
    print(details)


def run_cli(profile, *args):
    if not shutil.which(CLI) and not Path(CLI).is_file():
        raise ValueError("Arduino CLI was not found. Install Arduino IDE or set ARDUINO_CLI to arduino-cli.exe.")
    if profile == "4.9":
        data, sketchbook = ARDUINO15, SKETCHBOOK
    else:
        data, sketchbook = ROOT / profile / "data", ROOT / profile / "sketchbook"
    env = dict(os.environ, ARDUINO_DIRECTORIES_DATA=str(data),
               ARDUINO_DIRECTORIES_USER=str(sketchbook),
               ARDUINO_DIRECTORIES_DOWNLOADS=str(ROOT / "downloads"),
               ARDUINO_UPDATER_ENABLE_NOTIFICATION="false")
    if profile != "4.9" and args and args[0] == "compile" and (library(profile) / "src/Sensors/I2C/Loom_SEN66").is_dir():
        # The 4.8 archive supplies Sensirion Core, but this branch also needs the sensor driver.
        sensor = PLATFORM49 / "libraries/arduino-i2c-sen66"
        if (sensor / "src/SensirionI2cSen66.h").is_file():
            args = (*args, "--library", str(sensor))
        elif not any((sketchbook / "libraries").glob("*/src/SensirionI2cSen66.h")):
            print("Installing Sensirion I2C SEN66 1.2.0 in the 4.8 sketchbook…", flush=True)
            subprocess.run([CLI, "lib", "install", "Sensirion I2C SEN66@1.2.0", "--no-deps"], env=env, check=True)
            if not any((sketchbook / "libraries").glob("*/src/SensirionI2cSen66.h")):
                raise ValueError(f"Arduino CLI did not install the SEN66 library in {sketchbook}")
    # The IDE may have updated its installed-package index. The selected data
    # directory and sketchbook determine what this CLI invocation can resolve.
    return subprocess.run([CLI, *args], env=env, check=True)


def build_bench(profile, port):
    if profile == "4.9":
        raise ValueError("Select a 4.8 profile to build this LTE bench sketch")
    repo = library(profile)
    if not has_bench_hooks(repo):
        install_bench_example(repo)
    source_sketch = LOOM / BENCH_EXAMPLE
    settings = source_sketch / "arduino_secrets.h"
    if not settings.is_file():
        settings = repo / BENCH_EXAMPLE / settings.name
    if port and not settings.is_file():
        raise ValueError("Copy bench_settings.h to arduino_secrets.h and configure it before uploading")
    with tempfile.TemporaryDirectory(prefix="b-", dir=ROOT) as temporary:
        build = Path(temporary)
        sketch = build / source_sketch.name
        sketch.mkdir()
        for name in ("LoomLTEBench.ino", "bench_settings.h"):
            shutil.copy2(source_sketch / name, sketch)
        if settings.is_file():
            shutil.copy2(settings, sketch)
        revision = git(repo, "rev-parse", "--short=12", "HEAD", capture=True).strip()
        if git(repo, "status", "--porcelain", "--untracked-files=normal", "--", "src", "library.properties", capture=True):
            revision += "-dirty"
        (sketch / "bench_build.h").write_text(f'#define LOOM_BENCH_BUILD "{profile} {revision}"\n', encoding="ascii")

        out = build / "out"
        run_cli(profile, "compile", "--fqbn", FQBN,
                "--build-path", str(out), "--jobs", "4", str(sketch))
        if port:
            run_cli(profile, "upload", "--fqbn", FQBN, "--port", port,
                    "--input-dir", str(out), str(sketch))


def menu():
    print(f"Loom CLI profile: {selected()}\n"
          "1. Select 4.9 / 4.9-joshfixes\n"
          f"2. Prepare and select 4.8 / {EXACT}\n"
          f"3. Prepare and select 4.8 LTE stability / {CANDIDATE}\n"
          "4. Verify the selected profile and list attached boards\n"
          "5. Compile the LTE bench sketch\n"
          "6. Compile and upload the LTE bench sketch\n"
          "7. Choose LTE bench tests or run all")
    choice = input("Select an option: ").strip()
    selections = {"1": "4.9", "2": "4.8", "3": CANDIDATE_PROFILE}
    if choice in selections:
        profile = selections[choice]
        prepare(profile, None, None)
        select(profile)
    elif choice in ("4", "5", "6"):
        profile = selected()
        print(verify_profile(profile), flush=True)
        if choice == "4":
            run_cli(profile, "board", "list")
        else:
            port = input("Serial port (e.g. COM5): ").strip() if choice == "6" else None
            if choice == "6" and not port:
                raise ValueError("A serial port is required to upload")
            build_bench(profile, port)
    elif choice == "7":
        env = dict(os.environ, LOOM_PROFILE_HOME=str(ROOT))
        return subprocess.run([sys.executable, str(HERE / "bench_console.py")], env=env).returncode


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command")
    installation = commands.add_parser("prepare")
    installation.add_argument("profile", choices=PROFILES)
    installation.add_argument("--archive", type=Path)
    installation.add_argument("--remote")
    commands.add_parser("select").add_argument("profile", choices=PROFILES)
    commands.add_parser("status")
    commands.add_parser("cli").add_argument("args", nargs=argparse.REMAINDER)
    commands.add_parser("bench").add_argument("--upload", metavar="PORT")
    options = parser.parse_args()

    if options.command == "prepare":
        prepare(options.profile, options.archive, options.remote)
    elif options.command == "select":
        select(options.profile)
    elif options.command:
        profile = selected()
        print(verify_profile(profile), flush=True)
        if options.command == "cli":
            run_cli(profile, *options.args)
        elif options.command == "bench":
            build_bench(profile, options.upload)
    else:
        return menu()


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
