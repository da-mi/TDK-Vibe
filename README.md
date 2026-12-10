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


## Using TDK Vibe

### Wi-Fi setup and dashboard

TDK Vibe runs its web server on the ESP32-C6; no separate server or app is needed. On first boot, or if it cannot connect to its saved network, the device starts an open Wi-Fi network named **TDK-Vibe-Setup**. Connect to it and open the setup page at the IP address shown on the display. Enter the Wi-Fi network name and password you want the device to use. The settings are saved, and the device restarts to connect. If it cannot connect within 15 seconds, it returns to setup mode.

A mobile phone hotspot is a convenient network to use: enter the hotspot’s Wi-Fi name and password during setup. Once the ESP32 is connected, open the IP address shown on its status screen in a browser on a device connected to the same hotspot. You can also try `http://tdkvibe.local` on a network that supports mDNS.

The dashboard shows live accelerometer and gyroscope readings, a 3D orientation view, and shock alerts. It also lets you adjust the display backlight, LED and background colors, shock threshold, and UTC offset. The clock screen gets its time from NTP, so it needs an internet connection.

### On-device screens

Short-press the **BOOT** button to cycle through these screens:

1. **Status** — Wi-Fi mode, network name, IP address, LED color, and current accelerometer and gyroscope readings.
2. **Accelerometer plot** — scrolling X, Y, and Z acceleration traces in g.
3. **Gyroscope plot** — scrolling X, Y, and Z rotation-rate traces in degrees per second (dps).
4. **Accelerometer bars** — live bars and values for the three acceleration axes.
5. **Clock** — date and time, synchronized over the network; the layout changes with device orientation.

Hold **BOOT** for 5 seconds to reset Wi-Fi credentials and settings.

### Sensor fusion and orientation

The MPU-6050 supplies acceleration and rotation-rate measurements. The firmware combines these readings using a Mahony AHRS sensor-fusion algorithm, producing an orientation quaternion and roll, pitch, and yaw angles. The dashboard uses the quaternion to animate its 3D orientation view and displays the angles alongside it. Because the MPU-6050 has no magnetometer, yaw is not tied to magnetic north and can drift over time.
