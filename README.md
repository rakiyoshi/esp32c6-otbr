# ESP32-C6 OpenThread Border Router

A minimal setup for connecting an IKEA ALPSTUGA to Home Assistant using a single ESP32-C6.
It uses ESP-IDF's OpenThread stack and Wi-Fi connection helpers.

```text
ALPSTUGA ── Thread ── ESP32-C6 ── 2.4 GHz Wi-Fi ── LAN ── Home Assistant
```

ALPSTUGA supports [Matter over Thread](https://www.ikea.com/us/en/p/alpstuga-air-quality-sensor-smart-70609396/).
The ESP32-C6 routes traffic, and Home Assistant's Matter controller manages the sensor.
USB provides power, flashing, and CLI access. This project does not expose an OTBR REST API.

**Wi-Fi and Thread share the ESP32-C6's radio.**
The [official example](https://github.com/espressif/esp-idf/tree/v5.5.6/examples/openthread/ot_br) also describes the performance limits of a single-chip setup.
This configuration is intended for testing with a small number of devices. If it is not stable enough, switch to an RCP setup with separate radios.
Connection to a physical ALPSTUGA has not been tested.

## Requirements

- An ESP32-C6 development board with at least 4 MB of flash and a native USB Serial/JTAG port, plus a USB data cable.
- A 2.4 GHz Wi-Fi network that connects the ESP32-C6, Home Assistant, and your phone to the same LAN.
- A LAN that allows IPv6, ICMPv6, and mDNS multicast. Avoid guest Wi-Fi and AP client isolation. IPv6 service from your internet provider is not required.
- Home Assistant with the Matter integration and Matter Server, plus a phone with Bluetooth and the Home Assistant Companion app.
- An ALPSTUGA and its Matter QR code or setup code.

## Build and flash

Use ESP-IDF **v5.5.6**. The additional mDNS component is pinned in `dependencies.lock`.
Install [mise](https://mise.jdx.dev/getting-started.html) to manage the Python, CMake, and Ninja versions pinned in `mise.toml`.
ESP-IDF's installer manages the SDK-specific compiler, `idf.py`, flashing tools, and Python dependencies for the pinned SDK release.
The following commands are for Linux/macOS. See the [ESP-IDF setup guide](https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32c6/get-started/linux-macos-setup.html) for required OS packages.

```sh
cd /path/to/esp32c6-otbr
mise install
mise exec -- bash

git clone --branch v5.5.6 --depth 1 --recursive --shallow-submodules \
  https://github.com/espressif/esp-idf.git ~/esp/esp-idf-v5.5.6
~/esp/esp-idf-v5.5.6/install.sh esp32c6
. ~/esp/esp-idf-v5.5.6/export.sh

idf.py set-target esp32c6
idf.py menuconfig
```

The shallow clone omits repository and submodule history to reduce the download. The SDK itself is still large; `install.sh esp32c6` limits the installed toolchains to the ESP32-C6 target.

For each new terminal, enter the project directory, run `mise exec -- bash`, and source the SDK's `export.sh` before running build, flash, or test commands.

Set your Wi-Fi SSID and password under `Example Connection Configuration`, then save.
Your local settings are stored in `sdkconfig`, which is excluded from Git. Do not put secrets in the shared `sdkconfig.defaults` file.

Connect to the board's **native USB** port and run the following command, replacing the port as needed.
On boards with two USB ports, the USB-to-UART port does not provide CLI access.

```sh
idf.py -p /dev/ttyACM0 build flash monitor
```

On macOS, use `/dev/cu.usbmodem...`; on Windows, use `COM...`.
For WSL, attach the USB device to WSL first. Press `Ctrl+]` to exit the monitor.
The `esp32c6>` prompt appears once Wi-Fi is connected.

## Configure the Thread network

If you do not have an existing Thread network, create one through the CLI **once during initial setup**. OpenThread generates random keys and stores them in NVS.

```text
ot dataset init new
ot dataset networkname esp32c6-otbr
ot dataset commit active
ot ifconfig up
ot thread start
```

To join an existing network, import its Active Operational Dataset TLVs instead of creating a new network above.
If Home Assistant has the credentials, you can obtain them from the Thread network information screen.
Replace `<TLVS>` below with the actual hexadecimal string.

```text
ot dataset set active <TLVS>
ot ifconfig up
ot thread start
```

The SDK CLI limits imports to TLVs of at most 236 hexadecimal characters (118 bytes).
This minimal configuration does not support longer datasets.

In either case, wait a few seconds and check the state.

```text
ot state
ot dataset active -x
```

The `state` command returns `leader` for a standalone network, or a role such as `router` on an existing network.
Use the hexadecimal string from `dataset active -x` in the next step. **It contains network keys. Do not publish it in issues, logs, screenshots, or Git.**

The saved network starts automatically after a reboot. You do not need to repeat the initial setup.
Normal firmware flashing preserves NVS. `erase-flash` and `ot factoryreset` erase credentials, requiring you to configure the network again.

## Add ALPSTUGA to Home Assistant

1. Set up the Matter integration and Matter Server in Home Assistant. See the [official instructions](https://www.home-assistant.io/integrations/matter/).
2. Open **Settings → Connectivity → Thread** (in older versions, **Settings → Devices & services → Thread → Configure**). Add the Thread integration if it has not been discovered.
3. From the top-right menu, select **Add dataset from TLV** and enter the hexadecimal string from `ot dataset active -x`. Set the resulting network as your preferred network.
4. Send the credentials to your phone using the [official Thread instructions](https://www.home-assistant.io/integrations/thread/). On Android, open **Settings → Companion app → Troubleshooting → Sync Thread credentials** in the Companion app. On iPhone, use **Send credentials to phone** on the Thread screen. Labels may vary by app version.
5. Enable Bluetooth on your phone and put ALPSTUGA into pairing mode according to its manual. Add a Matter device in the Companion app and scan ALPSTUGA's QR code.
6. Confirm that the sensor appears on Home Assistant's device screen and its measurements update.

Configure this setup through Home Assistant's Thread integration. You do not need to install the OpenThread Border Router app in Home Assistant.
Pairing can fail if your phone uses different Thread credentials, so check the preferred network and the credential sync result.

## Troubleshooting

- If `ot state` returns `disabled`, check the dataset configuration and startup commands above.
- If Home Assistant cannot discover the router, check that IPv6 and mDNS work on the same LAN and that AP isolation is disabled. On Linux, use `avahi-browse -rt _meshcop._udp` to check the Border Router's advertisement.
- If a Linux host running Home Assistant or Matter Server does not obtain a route to Thread, see the [official example's IPv6 instructions](https://github.com/espressif/esp-idf/tree/v5.5.6/examples/openthread/ot_br#bidirectional-ipv6-connectivity). You may need `accept_ra=2` and `accept_ra_rt_info_max_plen=128` on the relevant LAN interface.
- If Wi-Fi fails to connect, correct the settings with `idf.py menuconfig`, rebuild, and flash again. Check the terminal for Wi-Fi connection errors.

## Validation

Build with `idf.py build`. On hardware, create a new dataset, reboot, and check for `Saved Thread network started` and an unchanged dataset.
Also verify ALPSTUGA pairing, measurement updates, and recovery after an ESP32-C6 reboot or a temporary Wi-Fi disconnection.

On a dedicated test board, the following test checks startup without a dataset and dataset persistence across a reboot.
It requires an image built with your Wi-Fi settings and a board without a configured Thread dataset. The test creates a new network.

```sh
python -m pip install --upgrade 'esptool~=4.14' 'pytest-embedded-idf<2' 'pytest-embedded-serial-esp<2'
python -m pytest tests/test_boot.py --embedded-services esp,idf --target esp32c6 --app-path . --build-dir build
```

Test output also contains credentials. Run the test locally and do not publish the generated logs.

## Publishing and licensing

The code in this repository is available under the [MIT License](LICENSE). This is not an official IKEA or Espressif project.
ESP-IDF, OpenThread, mDNS, and the SDK's prebuilt libraries are covered by their respective licenses.
The implementation follows the startup sequence in [Espressif's CC0 example](https://github.com/espressif/esp-idf/tree/v5.5.6/examples/openthread/ot_br).

`sdkconfig`, build outputs, and logs are excluded through `.gitignore`.
Your Wi-Fi password is also embedded in the firmware. Do not publish `.bin` files built with your personal settings.
