"""Hardware smoke test; use a dedicated board with no Thread dataset."""


def test_dataset_survives_reboot(dut):
    dut.expect_exact("Configure a Thread dataset using the ot CLI", timeout=90)
    dut.expect_exact("esp32c6>")
    for command in (
        "ot dataset init new",
        "ot dataset networkname otbr-test",
        "ot dataset commit active",
        "ot ifconfig up",
        "ot thread start",
    ):
        dut.write(command)
        dut.expect_exact("Done")
        dut.expect_exact("esp32c6>")

    dut.write("ot dataset active -x")
    before = dut.expect(rb"\r?\n([0-9a-f]{100,})\r?\n").group(1)
    dut.expect_exact("Done")
    dut.expect_exact("esp32c6>")
    dut.serial.hard_reset()
    dut.expect_exact("Saved Thread network started", timeout=90)
    dut.expect_exact("esp32c6>")
    dut.write("ot dataset active -x")
    after = dut.expect(rb"\r?\n([0-9a-f]{100,})\r?\n").group(1)
    assert before == after
