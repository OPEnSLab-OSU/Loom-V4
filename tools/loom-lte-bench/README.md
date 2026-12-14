# Loom package selector and LTE bench

## Select a package and branch

Double-click **Switch-Loom.cmd**. Option 1 selects the installed `4.9-joshfixes` checkout. Option 2 prepares the official 4.8 package with `release/4.8-restore-allFeats-LTEStability` when that branch is available. Option 3 prepares and selects the existing `release/4.8-restore-LTEStability` checkout, based on `e43ec343441e390f6c9ad8be6fc9229e7e69ea95` with the local LTE backport. The exact branch was absent from the current `origin` refs.

The launcher selects the Arduino CLI environment used by its own `cli` and `bench` commands. The Arduino IDE continues to use its normal Arduino15 configuration. The 4.8 profile has its own data folder, sketchbook, and Git checkout under `%LOCALAPPDATA%\LoomProfiles`. Its stock Loom library is retained in `stock-Loom`. The official 4.8 download is under the `v4.8.0` release tag and matches the original 4.8 index SHA-256 `167ee0566b1eb34f31139923077ae8b6bac3d753d67d8bca55f101c4eed1a7d4`. The profiles share installed Arduino toolchain binaries. If the source contains the SEN66 driver, its build also uses the existing SEN66 1.2.0 library from the 4.9 package. The 4.8 package supplies Sensirion Core 0.6.0 and the remaining platform libraries. [Official 4.8.0 release](https://github.com/OPEnSLab-OSU/Loom-V4/releases/tag/v4.8.0)

From this directory, these commands use Python 3.11 or newer and the Arduino CLI bundled with the IDE. Set `ARDUINO_CLI` if yours is installed elsewhere.

```powershell
.\Switch-Loom.cmd status
.\Switch-Loom.cmd select 4.8-candidate
.\Switch-Loom.cmd cli core list
.\Switch-Loom.cmd cli board list
.\Switch-Loom.cmd select 4.9
```

For an exact branch hosted on a different remote, run `.\Switch-Loom.cmd prepare 4.8 --remote <git-url>` followed by `.\Switch-Loom.cmd select 4.8`. `prepare` also accepts `--archive <path-to-zip>` for a local copy of the checksum-matched package.

## SARA-R5 and SIM7090G on 4.8

The existing `4.8-candidate` checkout has the SARA-R5 and SIM7090G backport on `release/4.8-restore-LTEStability`. TinyGSM 0.12.0 is installed directly in that platform's `libraries/TinyGSM` folder. The stock 0.11.5 library is saved in `stock-TinyGSM`, outside the platform's library search path. [Backport patch](patches/4.8-lte-multimodem.patch)

Use the same two [standalone sketches](../../examples/Internet/Connectivity/LTE/README.md#sara-r5-and-sim7090g) and their one-line modem selectors. Set the SIM's APN and follow the power setup for the chosen board. From this directory, compile them with the selected 4.8 profile.

```powershell
.\Switch-Loom.cmd select 4.8-candidate
.\Switch-Loom.cmd cli compile --fqbn loom4:samd:adafruit_feather_m0 ..\..\examples\Internet\Connectivity\LTE_SARA_R5
.\Switch-Loom.cmd cli compile --fqbn loom4:samd:adafruit_feather_m0 ..\..\examples\Internet\Connectivity\LTE_SIM7090G
```

## Set up the bench

1. Use a Loomified Feather M0, a SARA-R4 LTE board, a Hypnos V3.3 with a dedicated test SD card, and an active SIM. Open the [LoomLTEBench example](../../examples/Internet/Connectivity/LoomLTEBench/README.md), copy `bench_settings.h` to `arduino_secrets.h` beside the sketch, and enter your test settings. Use a dedicated bench topic, `loom-bench/LTEBench1`, and a port on the same server that reliably rejects broker connections.
2. Prepare the 4.8 LTE-stability package once with `.\Switch-Loom.cmd prepare 4.8-candidate`. This installs the example and MQTT bench hooks into the 4.8 Loom checkout. Upload from the example in an Arduino IDE configured for that package, or select the 4.8 profile and run `.\Switch-Loom.cmd bench --upload COM5` with the Feather's port.
3. Close Serial Monitor and double-click `Run-LTE-Bench.cmd` in the example folder. The launcher checks Python and the console installs its private PySerial dependency if needed. The console logs timestamped serial output, test verdicts, and the firmware profile and commit when built by the CLI launcher.

For standalone SARA-R5 or SIM7090G bring-up, use [the updated 4.8 LTE-stability library](#sara-r5-and-sim7090g-on-48) or `4.9-joshfixes`. The automated fault sketch uses SARA-R4.

## Select and run tests

On Linux, use the shell launcher beside the sketch for either the watchdog monitor or the LTE fault tests. [Linux terminal commands](../../examples/Internet/Connectivity/LoomLTEBench/README.md#linux-watchdog-monitor)

Open `Run-LTE-Bench.cmd` beside the example or choose **7. Choose LTE bench tests or run all** in `Switch-Loom.cmd`. Enter one or more test numbers in the order you want to run them, or choose **Run all tests in sequence**. The command line supports the same choices.

```powershell
python bench_console.py --list
python bench_console.py --check-dependencies
python bench_console.py COM5
python bench_console.py COM5 packet
python bench_console.py COM5 broker broker-lte-exhaust exhaust-metadata exhaust-single exhaust-batch
python bench_console.py COM5 all --log bench-fixture.log
```

`--list` shows the run-all order. The RF and brownout cases pause for the operator. `--timeout` sets the deadline per command in seconds and defaults to 900 seconds. Fault cases establish a live single-publish acknowledgement before fault injection. If a preceding case leaves the modem offline, the runner tries reinitialization before deciding the next case is inconclusive. It continues after completed tests that fail and returns exit code 1 for any failed or inconclusive case. Exit code 2 records an interrupted serial session or a missing completion marker.

## Case acceptance

| Case | Evidence checked by the runner |
| --- | --- |
| `status`, `metadata`, `single`, `batch` | Check live LTE health and a real QoS 1 publish through each public publishing route before testing faults. |
| `registration` | The RF fixture attenuates the link while the modem stays powered. The sketch waits up to 90 seconds for a responsive, unregistered modem, then starts a normal publish. Restore RF when the console reports that Loom entered registration recovery. The same publish must recover connectivity and receive an ACK. |
| `packet` | The sketch requests PDP context 1 deactivation with `AT+CGACT=0,1`. The modem must remain responsive and registered while the Loom data-packet diagnostic reports disconnected. The same publish must enter data recovery and receive an ACK. Use `--external-packet-fixture` if your modem or network cannot keep registration active during the local deactivation. The fixture must hold the packet context down until the console prompts you to allow recovery. |
| `broker` | LTE is healthy before and after. `connectToBroker()` uses the configured rejecting port and logs eleven failed broker attempts, the retry-limit marker, and a false return. |
| `broker-lte-exhaust` | The separate LTE-recovery loop inside `connectToBroker()` receives eleven counter checks and ten failed recovery calls. The bench simulates persistent packet loss while observing the original loop, shutdown request, disabled-module flags, false return, and zero broker connections. The LTE supply stays up for the next case. |
| `exhaust-metadata`, `exhaust-single`, `exhaust-batch` | Each public publish route must make eleven failed calls to `publishMessage()`, the initial send and ten retries. A pass requires zero ACKs and a false return. The batch case writes one sample through Hypnos SD and checks `batch.shouldPublish()` first. |
| `brownout` | A one-shot supply fixture uses the rising edge on `BROWNOUT_TRIGGER_PIN` to time a dip on the LTE supply while the Feather stays powered. Use the LTE rail trace together with a modem transmit indicator or UART trace to confirm overlap with the original PUBLISH. The GPIO window brackets `endMessage()`, which includes both writing and waiting for an ACK. A pass also requires an interrupted original publish, restored diagnostics, and a new QoS 1 ACK. |
| `tenth-*` | Force the first nine sends to fail and require the tenth send to get a QoS 1 ACK. |
| `retry10-*` | Force the first send and nine retries to fail and require a QoS 1 ACK on the tenth retry, which is send eleven. |

The LTE candidate's publish implementation has two source-level issues that these tests expose. Its healthy-LTE retry helper calls `disconnectFromBroker()` and returns `true` without reopening the MQTT session. Its `publishData()` then resets the counter and returns `true` after all send attempts fail. The fault hook only returns a synthetic failure for the requested attempts. Each subsequent attempt goes through the original code and the runner independently checks the return value and the actual MQTT acknowledgement. The retry-boundary cases can therefore fail on the candidate even when the serial command reports success.

PDP context activation can vary with the modem variant and network. The packet test requires the Loom diagnostic to confirm the intended state before it attempts recovery. [u-blox SARA-R4 application note](https://content.u-blox.com/sites/default/files/SARA-R4-Application-Development_AppNote_UBX-18019856.pdf#page=40)

## Execution and source anchors

```mermaid
flowchart TD
    A[setup opens serial and sets trigger low] --> B[loop dispatches line command to runCase]
    B --> C[init enables Hypnos and initializes Loom LTE]
    B --> D[status, observed RF loss, or packet context deactivation]
    B --> E[broker case selects reject port]
    B --> F[metadata, single or one-row SD batch]
    B --> G[brownout arms GPIO for first publish]
    D --> H[Publish through connectToBroker and prove LTE recovery]
    E --> I[Loom connectToBroker]
    B --> O[Simulate persistent packet loss for the LTE recovery limit]
    O --> I
    F --> J[Loom MongoDB public publish and MQTT publishData]
    G --> J
    J --> K[publishMessage entry counts or forces a failure]
    K --> L[Real endMessage brackets TX and checks for ACK]
    G --> M[Check LTE health and run a fresh publish probe]
    H --> N[Console evaluates markers and records the result]
    I --> N
    L --> N
    M --> N
```

The sketch and console anchors are in the [LoomLTEBench example folder](../../examples/Internet/Connectivity/LoomLTEBench). The Loom anchors are relative to the updated 4.8 LTE-stability checkout. The protocol and retry verdicts live in `Console.command()`, `publish_verdict()`, `broker_verdict()`, `brownout_verdict()`, and `run_case()`.

| Flow | Exact sketch anchor | Delegated source anchor and behavior |
| --- | --- | --- |
| Initialize | `Manager manager("LTEBench", 1);`, `Loom_LTE lte(manager, LTE_APN, LTE_USER, LTE_PASSWORD, LTE_POWER_PIN, LTE_BOARD);`, `manager.beginSerial();`, `hypnos.enable();`, `manager.initialize();` | `src/Loom_Manager.cpp:47` opens serial and `:219` initializes registered modules. `src/Hardware/Loom_Hypnos/Loom_Hypnos.cpp:55` enables rails and starts SD and RTC setup. `src/Internet/Connectivity/Loom_LTE/Loom_LTE.cpp:67` starts LTE through `power_up()`. |
| Observe and recover LTE | `auto health = lte.getDiagnostics();`, `if (!loss.modemResponsive || loss.registered)`, `fixtureModem.sendAT("+CGACT=0,1");`, `bool published = mqtt.publish();` | `Loom_LTE.cpp:618` reads modem responsiveness, registration, and GPRS connectivity. `Loom_MongoDB.cpp:53` starts broker connection, and `MQTTComponent.cpp:25` and `:231` dispatch LTE recovery. `Loom_LTE.cpp:431` chooses recovery by the modem readings, `:350` and `:378` handle registration, and `:410` handles packet data. The packaged `TinyGSM/src/TinyGsmGPRS.tpp:167` checks attachment and a nonzero local IP. |
| Exhaust broker retries | `mqtt.resetSession(MQTT_REJECT_PORT);`, `mqtt.setMaxRetries(11);`, `bool result = mqtt.connectToBroker();` | `src/Internet/Logging/MQTTComponent/MQTTComponent.cpp:16` owns broker connection. `:61` checks `retryAttempts >= maxRetries` before the next connect. |
| Exhaust LTE recovery inside broker connection | `lte.simulatePacketLoss(before);`, `bool result = mqtt.connectToBroker();`, `Serial.print(F("BENCH MODULES "));` | `MQTTComponent.cpp:25` calls `incrementRetries()`. `src/Internet/Connectivity/NetworkComponent.h:56` allows ten recovery calls. `MQTTComponent.cpp:35` checks whether the connection recovered before disabling the modules and returning `false`. |
| Send metadata, single and batch | `return mqtt.publishMetadata(metadata);`, `manager.addData("Bench", "sample", millis());`, `hypnos.logToSD();`, `if (!batch.shouldPublish())`, `return mqtt.publish(batch);`, `return mqtt.publish();` | `src/Internet/Logging/Loom_MongoDB/Loom_MongoDB.cpp:60`, `:102`, and `:168` call `publishData()` for single, metadata, and batch. `src/Hardware/Loom_Hypnos/Loom_Hypnos.cpp:641` calls the SD logger, `SDManager.cpp:317` writes batch lines and advances the count, and `src/Hardware/Loom_BatchSD/Loom_BatchSD.cpp:12` gates upload on that count. |
| Count publish attempts and ACKs | `BenchMongoDB::allowPublishAttempt()`, `BenchMongoDB::onPublishSendStart()`, `BenchMongoDB::onPublishSendEnd(bool sent)` | The [4.8 MQTT patch](patches/4.8-bench-hooks.patch) calls these hooks in `MQTTComponent::publishMessage()` around `mqttClient.endMessage()`. `MQTTComponent::publishData()` and `shouldRetryPublish()` implement retries and recovery, and `src/Internet/Connectivity/NetworkComponent.h:56` allows ten retries. Packaged `ArduinoMqttClient/src/MqttClient.cpp:203` sends the buffered payload and waits for the configured QoS acknowledgement. |
| Capture brownout and republish | `brownoutArmed = true;`, `digitalWrite(BROWNOUT_TRIGGER_PIN, active ? HIGH : LOW);`, `bool recovered = online(health) || lte.reconnect();`, `bool probe = healthy && mqtt.publish();` | The trigger is active across the real MQTT send and ACK wait. Recovery delegates to `Loom_LTE.cpp:431` and the probe uses the normal single-publish entry point. |
