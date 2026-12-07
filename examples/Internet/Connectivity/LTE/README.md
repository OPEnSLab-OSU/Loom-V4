# LTE

Connects to an LTE network using Loom LTE.

For the automated SARA-R4 fault tests, open [LoomLTEBench](../LoomLTEBench/README.md).

## Required Credentials

**`arduino_secrets.h`** — defines LTE network credentials:

```c
#define NETWORK_NAME "your-network-name"
#define NETWORK_USER "your-username"
#define NETWORK_PASS "your-password"
```

## SARA-R5 and SIM7090G

- [LTE_SARA_R5](../LTE_SARA_R5/LTE_SARA_R5.ino) targets the OPEnS Jolteon. It enables the LTE supply on GPIO6 before Loom drives PWR_ON on A5.
- [LTE_SIM7090G](../LTE_SIM7090G/LTE_SIM7090G.ino) targets the MIKROE LTE IoT 14 Click on `Serial1`. Power the Click with its PWR button before starting the sketch. See the [existing Click wiring guide](https://github.com/OPEnSLab-OSU/Loom-V4/blob/bf5742a23d/examples/Internet/Connectivity/LTE_SIM7090G_Console/README.md#wiring).

Set `APN`, `APN_USER` and `APN_PASSWORD` in the selected sketch. Use a Loomified Feather M0 and open Serial Monitor at 115200 baud. The sketches build with `4.9-joshfixes` and with the updated 4.8 LTE-stability checkout. Each sketch passes its one-line `LOOM_LTE_MODEM` selection into the `Loom_LTE` constructor, initializes through `Manager`, then repeats the same connection check as the minimal LTE example. Startup and wiring are specific to each board. [TinyGSM dependency and source references](include/TinyGSM.md)
