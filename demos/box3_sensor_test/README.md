# BOX-3 SENSOR-01 Test

`box3_sensor_test` is a console-only verification application for the
ESP32-S3-BOX-3-SENSOR-01 temperature/humidity sensor.  Board bring-up exposes
I2C1 as `/dev/i2c1` and the board-private AHT30 driver as `/dev/aht0`.

Build from the openvela root:

```bash
./build.sh vendor/espressif/boards/esp32s3/esp32s3-box-3/configs/box3_sensor_test/ -j8
```

After flashing and connecting the SENSOR-01 dock before power-on:

```text
nsh> ls /dev/aht0 /dev/i2c1
nsh> box3_sensor_test --once
nsh> box3_sensor_test
```

When diagnosis is needed, scan I2C1 first. The sensor should acknowledge at
address `0x38`:

```text
nsh> i2c bus
nsh> i2c dev -b 1 38 38
nsh> i2c dev -b 1 -z 38 38
```
