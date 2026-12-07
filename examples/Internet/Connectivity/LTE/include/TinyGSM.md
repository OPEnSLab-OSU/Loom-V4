# TinyGSM for the standalone LTE sketches

Both sketches use TinyGSM **0.12.0**, which provides `TinyGsmClientSaraR5.h` and `TinyGsmClientSIM7080.h`. TinyGSM uses the SIM7080 driver for the SIM7090 family. [TinyGSM 0.12.0 release](https://github.com/vshymanskyy/TinyGSM/releases/tag/v0.12.0), [TinyGSM modem mappings](https://github.com/vshymanskyy/TinyGSM/blob/v0.12.0/src/TinyGsmClient.h)

| Profile | Loom and bundled dependencies |
| --- | --- |
| `4.9` | `4.9-joshfixes` already includes both modem drivers and TinyGSM 0.12.0. |
| `4.8-candidate` | The existing 4.8 platform and `release/4.8-restore-LTEStability` checkout, updated in place with the Loom backport and TinyGSM 0.12.0. The original TinyGSM 0.11.5 is saved in `stock-TinyGSM`. |

Both sketches use the same one-line `LOOM_LTE_MODEM` definition on 4.8 and 4.9. SARA-R4 is the default for legacy 4.8 constructors. [4.8 installation](../../../../../tools/loom-lte-bench/README.md#sara-r5-and-sim7090g-on-48), [4.8 backport patch](../../../../../tools/loom-lte-bench/patches/4.8-lte-multimodem.patch)

The full TinyGSM 0.12.0 library is installed beside Loom in `%LOCALAPPDATA%\LoomProfiles\4.8-candidate\data\packages\loom4\hardware\samd\4.8\libraries\TinyGSM`. Arduino CLI resolves TinyGSM from that directory for the 4.8 LTE-stability build.

## Sketch flow

```mermaid
flowchart LR
    A[Sketch define selects the Loom modem instance] --> B[Open USB serial]
    B --> C[SARA-R5 sketch enables Jolteon LTE supply]
    B --> D[SIM7090G starts with Click already powered]
    C --> E[Manager initializes Loom LTE]
    D --> E
    E --> F[Loom probes AT and opens packet data]
    F --> G[Run Loom connection check]
    G --> H[Pause 5000 ms]
    H --> G
```

| Feature | Sketch anchor | Loom implementation |
| --- | --- | --- |
| Select driver | `#define LOOM_LTE_MODEM LTE_MODEM::SARA_R5` or `#define LOOM_LTE_MODEM LTE_MODEM::SIM7090` | [`Loom_LTE.cpp`, constructor](../../../../../src/Internet/Connectivity/Loom_LTE/Loom_LTE.cpp#L5) calls `createLteModem(modemType, SerialAT)`. The [factory](../../../../../src/Internet/Connectivity/Loom_LTE/Loom_LTE_Modem.cpp#L7) dispatches to the [R5 adapter](../../../../../src/Internet/Connectivity/Loom_LTE/Loom_LTE_SaraR5.cpp#L7) or the [SIM7090 adapter](../../../../../src/Internet/Connectivity/Loom_LTE/Loom_LTE_Sim7090.cpp#L6). |
| Start the hardware | R5 uses `pinMode(LTE_SUPPLY_ENABLE_PIN, OUTPUT);`, `delay(1000);`, and constructor arguments `A5, OPENS, -1`. SIM7090G uses the Click's button and arguments `-1, SPARKFUN, -1`. | [`powerBoardOn()`](../../../../../src/Internet/Connectivity/Loom_LTE/Loom_LTE.cpp#L27) handles the R5 PWR_ON sequence. For SIM7090, [`power_up()`](../../../../../src/Internet/Connectivity/Loom_LTE/Loom_LTE.cpp#L104) starts the modem on `Serial1` without pulsing power or reset. |
| Open LTE and verify routing | `manager.beginSerial();`, `manager.initialize();`, `lte.verifyConnection();`, `manager.pause(5000);` | [`Manager::initialize()`](../../../../../src/Loom_Manager.cpp#L219) initializes registered modules. [`Loom_LTE::initialize()`](../../../../../src/Internet/Connectivity/Loom_LTE/Loom_LTE.cpp#L82) calls `power_up()`, which starts `connect()` after modem initialization. [`verifyConnection()`](../../../../../src/Internet/Connectivity/Loom_LTE/Loom_LTE.cpp#L493) checks an HTTP socket over that data connection. |

In 4.8, the `Loom_LTE` constructor calls `createLteModem(modemType, SerialAT)` and uses the selected adapter throughout the existing LTE-stability registration, recovery, and socket path. The R5 adapter reuses `loomSaraR5OpenData()` to connect the internal IPv4 profile to CID 1. The SIM7090 adapter calls `modem.gprsConnect(apn, user, pass) && modem.isGprsConnected()` so the packet session must be up. These anchors are in the [4.8 patch](../../../../../tools/loom-lte-bench/patches/4.8-lte-multimodem.patch).
