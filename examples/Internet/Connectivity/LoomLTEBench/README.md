# Loom LTE fault bench

Use a Loomified Feather M0, SARA-R4 modem with an active SIM, and Hypnos V3.3 with a bench SD card. The example requires the updated Loom 4.8 LTE-stability library and its MQTT bench hooks.

1. Copy `bench_settings.h` to `arduino_secrets.h`. Set the SIM APN, board and power pin, and test MQTT server. Use a second port on that server that rejects connections for the broker test.
2. With the updated 4.8 package selected, open **File → Examples → Loom → Internet → Connectivity → LoomLTEBench** and upload. For the separate 4.8 CLI installation, use **Switch-Loom.cmd → 3** to prepare and select 4.8, then **6** to build and upload the same example.
3. Close Serial Monitor. Double-click `Run-LTE-Bench.cmd` in this folder, choose the Feather's COM port, then pick one, several, or all tests. The full run pauses for the RF and brownout fixtures. Keep the timestamped log.

The console launcher checks for Python 3.11 or newer. The console downloads and verifies PySerial 3.5 into its private cache when PySerial is missing. To check it without connecting a board, run `Run-LTE-Bench.cmd --check-dependencies`.

For the launcher-managed 4.8 package, TinyGSM 0.12.0 comes from the `INCLUDE_MOVE_UP` handoff or the installed 4.9 package. The build checks the installed Arduino CLI and supplies the SEN66 driver if the selected 4.8 checkout needs it.

## Linux watchdog monitor

Use the Loom 4.8 board package and the `release/4.8-restore-LTEStability` library checkout. Upload `LoomLTEBench.ino` from Arduino IDE and close Serial Monitor. The default sketch settings are sufficient for reset monitoring. In a terminal in this example folder, run the following with Python 3.11 or newer. [TinyGSM 0.12.0 setup](../../../../INCLUDE_MOVE_UP/README.md)

```sh
./Run-LTE-Bench.sh --check-dependencies
./Run-LTE-Bench.sh --watchdog /dev/ttyACM0 --log watchdog.log
```

Use the Feather's actual serial device. If it has a path under `/dev/serial/by-id/`, use that path so the monitor can reopen it after a USB reset even if its `ttyACM` number changes. On Debian or Ubuntu, a serial permission error typically means your account needs access to the port's `dialout` group.

Start the monitor before reproducing the reset. It logs the sketch's `BENCH BOOT reset=…` marker, labels watchdog resets `WATCHDOG RESET`, and resumes listening after USB reconnects. Press **Ctrl+C** to stop. Choose a new log filename for each run.

To run the LTE fault tests from Linux, use the same launcher with the port first. Pass a test name such as `packet`, pass `all` to run the full sequence, or omit the test name to open the menu.

```sh
./Run-LTE-Bench.sh /dev/ttyACM0 packet
./Run-LTE-Bench.sh /dev/ttyACM0 all
```
