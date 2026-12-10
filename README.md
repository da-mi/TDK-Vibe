# TDK Vibe

**TDK Vibe is a DIY project centered on a TDK InvenSense MPU-6050 IMU.** It reads the sensor's three-axis accelerometer and gyroscope data and brings that motion data to life on an ESP32-C6 device.

The MPU-6050 is the heart of the project: its live readings are shown on an ST7789 display as numeric status, scrolling acceleration and gyroscope plots, and acceleration bars. The firmware also calculates an orientation estimate and detects configurable shock events. A Wi-Fi dashboard provides a second way to view live IMU readings and adjust device settings.

## Device enclosure

The CAD renders show the assembled enclosure and an exploded view of its components.

![Assembled TDK Vibe enclosure](cad/assembly.png)

![Exploded TDK Vibe assembly](cad/rendering_exploded.JPG)

The 3D-printable shell model is available at [cad/imushell.STL](cad/imushell.STL).

## Hardware and build

- [Waveshare ESP32-C6-LCD-1.47](https://docs.waveshare.com/ESP32-C6-LCD-1.47?variant=ESP32-C6-LCD-1.47) development board with an integrated 1.47-inch ST7789 display
- TDK InvenSense [MPU-6050 IMU](https://product.tdk.com/system/files/dam/doc/product/sensor/mortion-inertial/imu/data_sheet/mpu-6000-datasheet1.pdf), connected over I2C (SDA: GPIO 18, SCL: GPIO 20). MPU-6050 modules are easy to find on Amazon; search for "MPU-6050 module".
- Use short wires and solder the IMU's SDA pin to GPIO 18 and SCL pin to GPIO 20 on the ESP32-C6 board.
- Solder the IMU's power and ground pins to the corresponding board pins (GND and 3.3V or 5V).
- Use 4 M2x6 screws to assemble the enclosure

Build with PlatformIO using the environment in `platformio.ini`:

```sh
pio run
```

The configured PlatformIO board target is `esp32-c6-devkitc-1` with the Arduino framework.
