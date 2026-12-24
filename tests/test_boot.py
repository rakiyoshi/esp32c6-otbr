"""Hardware smoke test for the native USB Spinel transport; stop OTBR first."""

import os
import time

import pytest


def test_usb_spinel_protocol_version():
    port = os.environ.get("ESP32C6_RCP_PORT")
    if not port:
        pytest.skip("Set ESP32C6_RCP_PORT to a flashed ESP32-C6's native USB port")

    import serial

    # HDLC frames with FCS: PROP_VALUE_GET(PROTOCOL_VERSION), then version 4.3.
    request = bytes.fromhex("7e 81 02 01 c5 b2 7e")
    expected = bytes.fromhex("7e 81 06 01 04 03 db 0a 7e")
    with serial.Serial(port, 460800, timeout=5, write_timeout=5, rtscts=False) as usb:
        # Opening the device may reset the board through DTR/RTS.
        time.sleep(2)
        usb.reset_input_buffer()
        usb.write(request)
        response = usb.read_until(expected, size=4096)
        assert response.endswith(expected), "No valid Spinel protocol-version reply over USB"
