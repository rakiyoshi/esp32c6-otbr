# ESP32-C6 USB Thread Radio

Connect an IKEA ALPSTUGA to Home Assistant with an ESP32-C6 attached over **native USB**.
The ESP32-C6 runs an OpenThread Radio Co-Processor (RCP). OpenThread Border Router (OTBR) runs in a container on the Linux host with the USB device, including a Kubernetes Node.

```text
ALPSTUGA ── Thread ── ESP32-C6 RCP ── USB ── Node / OTBR Pod
                                                │ IPv6 / LAN
                                         Home Assistant + Matter Server
```

The ESP32-C6 does not connect to Wi-Fi. The host provides the Thread stack, IPv6 routing, mDNS, and REST API; the ESP32-C6 provides the IEEE 802.15.4 radio.
ALPSTUGA supports [Matter over Thread](https://www.ikea.com/us/en/p/alpstuga-air-quality-sensor-smart-70609396/).
USB communication, Kubernetes deployment, and physical ALPSTUGA pairing have not yet been tested on hardware.

## Requirements

- An ESP32-C6 board with at least 4 MB of flash, an exposed **native USB Serial/JTAG** port, and a USB data cable. A USB-to-UART bridge port cannot carry this firmware's RCP traffic.
- A Linux host or Kubernetes Node with USB access, `/dev/net/tun`, IPv6 forwarding, and kernel support for the OTBR image's firewall (`ip6tables`/`ipset`).
- Home Assistant and Matter Server with IPv6 connectivity to Thread through OTBR and mDNS access on the LAN. They may run on other Nodes if those network requirements are met. See the [Matter integration instructions](https://www.home-assistant.io/integrations/matter/) for Matter Server setup.
- A LAN that allows IPv6, ICMPv6, and mDNS multicast, with your phone on the same LAN. IPv6 service from your internet provider is not required.
- A phone with Bluetooth and the Home Assistant Companion app, plus ALPSTUGA and its Matter setup code.

For a VM, pass the USB device through to the Linux VM. For WSL, attach it to WSL first; building in WSL does not make the device available to a separate Kubernetes Node.

## Migrate from the Wi-Fi firmware

**Before replacing the old firmware**, save the existing Thread Active Operational Dataset if you want to keep the same network and already-paired devices. With the old firmware's serial monitor, run:

```text
ot dataset active -x
```

Store the hexadecimal TLVs securely outside Git and import them into the host OTBR below. They contain network keys; do not publish them in logs, screenshots, or issues.
The old dataset in the ESP32-C6's NVS is not automatically imported by the host. This firmware does not erase NVS.

## Build and flash

Use ESP-IDF **v5.5.6** and [mise](https://mise.jdx.dev/getting-started.html) for the tools pinned in `mise.toml`.
ESP-IDF's installer manages the target compiler, `idf.py`, flashing tools, and SDK Python dependencies.
See the [ESP-IDF setup guide](https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32c6/get-started/linux-macos-setup.html) for OS prerequisites.

```sh
cd /path/to/esp32c6-otbr
mise install
mise exec -- bash

git clone --branch v5.5.6 --depth 1 --recursive --shallow-submodules \
  https://github.com/espressif/esp-idf.git ~/esp/esp-idf-v5.5.6
~/esp/esp-idf-v5.5.6/install.sh esp32c6
. ~/esp/esp-idf-v5.5.6/export.sh

idf.py -B build-usb -D SDKCONFIG=sdkconfig.local.usb -D IDF_TARGET=esp32c6 build
idf.py -B build-usb -D SDKCONFIG=sdkconfig.local.usb -p /dev/ttyACM0 flash
```

Skip cloning/installing the SDK if it is already installed. In each new terminal, run `mise exec -- bash` and source the SDK's `export.sh`.
A separate build directory and fresh `sdkconfig.local.usb` prevent old Wi-Fi/FTD settings in `sdkconfig` from overriding the USB RCP defaults. If that USB config was previously customized for another mode, back it up and regenerate it from `sdkconfig.defaults`.
Replace the serial device as needed (`/dev/cu.usbmodem...` on macOS, `COM...` on Windows).

Use the board's **native USB** connector for both flashing and operation. There is no `esp32c6>` prompt: the serial port carries binary Spinel frames instead of CLI text.
Application and bootloader text logs are disabled to keep them out of the RCP stream. ROM startup text may still appear during reset.
Close any serial monitor before starting OTBR. Stop OTBR before flashing or running the USB test.

## Host OTBR deployment

Deploy OTBR in your existing infrastructure. This repository supplies the ESP32-C6 firmware; it does not include Kubernetes manifests. The firmware's Spinel USB transport is independent of the container runtime.
Use the [official OTBR container documentation](https://openthread.io/guides/border-router/build-docker) for the image's device, network, and storage requirements.

On the Node with the ESP32-C6 connected, identify the native USB device and LAN interface:

```sh
ls -l /dev/serial/by-id/
ip -br link
```

Configure your OTBR workload with:

- **Placement:** pin a single OTBR Pod to the USB-connected Node using a Node label and `nodeSelector`/affinity. Prevent overlapping Pods during updates so they do not compete for the same radio.
- **Devices:** expose the native USB serial device as `/dev/ttyACM0` and expose `/dev/net/tun`. Prefer the host's `/dev/serial/by-id/` path when available. A `hostPath` mount alone does not grant device access through the runtime's device restrictions; use a suitable Device Plugin or a privileged container. `privileged` grants broad host access, so restrict it to a trusted workload.
- **Networking:** use `hostNetwork: true` for direct access to the Node's LAN and set `OT_INFRA_IF` to that LAN interface, such as `enp3s0`. The OTBR image requires network administration permissions (`NET_ADMIN` when using a Device Plugin with an otherwise unprivileged container). Ensure the Node has IPv6 forwarding and the necessary firewall support; a ClusterIP Service alone does not provide Thread IPv6 routing or mDNS multicast.
- **Radio URL:** set `OT_RCP_DEVICE=spinel+hdlc+uart:///dev/ttyACM0?uart-baudrate=460800`. Native USB uses CDC serial without hardware flow control. The `uart` URL scheme also applies to native USB; the baudrate setting does not set USB bus speed.
- **Persistence:** mount persistent storage at `/data` for the upstream OTBR container. Back it up securely because it contains Thread credentials.
- **REST API:** configure its listen address and endpoint so Home Assistant can reach it. `127.0.0.1` only works for clients sharing the same network namespace. For separate Pods/Nodes, use a reachable address and restrict access at the host/network level; the API can manage network credentials and should not be exposed publicly.

See the Kubernetes documentation for [hostPath volumes](https://kubernetes.io/docs/concepts/storage/volumes/#hostpath) and [Device Plugins](https://kubernetes.io/docs/concepts/extend-kubernetes/compute-storage-net/device-plugins/).

Enable forwarding and router advertisements on the Node. In the following example, **replace `enp3s0` with the same LAN interface used for `OT_INFRA_IF`**:

```sh
sudo tee /etc/sysctl.d/60-otbr.conf >/dev/null <<'SYSCTL'
net.ipv6.conf.all.forwarding = 1
net.ipv4.ip_forward = 1
net.ipv6.conf.enp3s0.accept_ra = 2
net.ipv6.conf.enp3s0.accept_ra_rt_info_max_plen = 64
SYSCTL
sudo sysctl -p /etc/sysctl.d/60-otbr.conf
```

These are persistent host routing settings. Coordinate OTBR's host firewall changes with your cluster's CNI and firewall configuration. Ordinary IPv4-only Pod networking is not sufficient for Matter Server to reach Thread devices; provide the required IPv6 routing and mDNS connectivity, for example through host networking on the same LAN.

## Configure the Thread network

After deploying OTBR, open its `ot-ctl` CLI inside the container. For Kubernetes, replace the namespace and Pod name below with your actual values:

```sh
kubectl -n <namespace> exec -it <otbr-pod> -- ot-ctl
```

For a **new** network only, run once:

```text
dataset init new
dataset networkname esp32c6-usb
dataset commit active
```

For an **existing** network, import its TLVs instead of creating a new dataset. Replace `<TLVS>` with the saved hexadecimal dataset (do not include the angle brackets):

```text
dataset set active <TLVS>
```

Then start Thread and check the role after a few seconds:

```text
ifconfig up
thread start
state
```

Expect `leader` for a standalone network, or `router`/`child` when joining an existing network. Each successful configuration command should print `Done`.
Thread credentials now persist in OTBR's host-side storage. OTBR automatically attaches to its saved network after restarting. Preserve the persistent volume across Pod replacement and upgrades; deleting that data loses the saved network credentials.

## Add ALPSTUGA to Home Assistant

1. In **Settings → Devices & services → Add integration**, add **OpenThread Border Router** using your OTBR REST API URL reachable from the Home Assistant Pod, such as `http://<otbr-node-lan-ip>:8081` when listening on that Node address.
2. Open **Settings → Connectivity → Thread** (older versions: **Settings → Devices & services → Thread → Configure**). If Home Assistant does not have the credentials, run `dataset active -x` in OTBR's `ot-ctl` CLI and select **Add dataset from TLV** in the Thread screen's menu. Mark the network as preferred.
3. Sync credentials to your phone using the [official Thread instructions](https://www.home-assistant.io/integrations/thread/). On Android, use **Settings → Companion app → Troubleshooting → Sync Thread credentials**; on iPhone, use **Send credentials to phone** on the Thread screen.
4. Ensure the Matter integration is connected to your Matter Server. Enable Bluetooth on your phone, put ALPSTUGA into pairing mode according to its manual, and add a Matter device in the Companion app using its QR code.
5. Confirm that ALPSTUGA's measurements update. For devices already paired to this Home Assistant Matter controller, import the original Thread dataset and check reconnection before attempting to pair them again.

## Troubleshooting and validation

- **RCP timeout / no response:** verify the native USB connector, data cable, device path, and Linux/VM USB access. Stop other programs opening the same serial device. Do not enable UART hardware flow control for native USB.
- **USB unplug/replug:** check the device path and runtime/Device Plugin mapping after reconnecting. Recreate the OTBR Pod if needed to pick up the current character device, preserving its persistent volume.
- **Build still uses Wi-Fi/FTD settings:** use the fresh USB configuration and build directory shown above. The firmware rejects an incompatible device mode, transport, or text console at compile time.
- **OTBR firewall startup errors:** check Node kernel support for IPv6, TUN, `ip6tables`, and `ipset`, and interaction with the CNI; see the official container setup. Do not disable the firewall to hide startup failures.
- **Thread works but Matter fails:** check IPv6 routing and mDNS on the LAN, host firewall rules, host networking for Home Assistant and Matter Server, and matching Thread credentials on your phone.
- **REST unavailable:** check the listen address, Service/Node endpoint, and firewall from Home Assistant's network namespace. A successful loopback request on the OTBR Node does not prove another Pod can access it.

Build with the commands above. On hardware, check that OTBR identifies the RCP, creates `wpan0`, and reaches `leader`/`router`. Verify that the dataset is unchanged after recreating the OTBR Pod, then test USB reconnection, ALPSTUGA pairing, measurement updates, and Node reboot recovery.

A small USB smoke test checks a complete Spinel protocol-version reply without creating or changing a Thread dataset. Flash first and stop OTBR/serial monitors, then run on the machine with USB access:

```sh
python -m pip install pytest pyserial
ESP32C6_RCP_PORT=/dev/ttyACM0 python -m pytest tests/test_boot.py
```

Without `ESP32C6_RCP_PORT`, the hardware test is skipped. This test checks USB transport only; it does not replace the OTBR and Matter checks above.

## Licensing

This repository is available under the [MIT License](LICENSE). It is not an official IKEA or Espressif project.
ESP-IDF, OpenThread, and the OTBR image have their respective licenses.
Firmware initialization follows [Espressif's CC0 RCP example](https://github.com/espressif/esp-idf/tree/v5.5.6/examples/openthread/ot_rcp).
Local configurations, `.env`, build outputs, and logs are excluded through `.gitignore`. Keep old Wi-Fi firmware and configs private because they may contain your Wi-Fi credentials.
