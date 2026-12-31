# OndaSense - ESP32 Wi-Fi Motion Detector

### Detect movement using your existing Wi-Fi network.

No cameras. No microphones. No additional motion sensors.

OndaSense turns an inexpensive ESP32 into a standalone motion detector
by analyzing changes in the Wi-Fi signals already present in your
home, office or workshop.

Whenever someone moves through a room, they slightly change the way
wireless signals travel through the surrounding environment.
OndaSense detects these changes and translates them into motion events.

The device features real-time monitoring, activity history, a built-in
web dashboard and optional smartphone notifications.

It can operate as a standalone monitoring station with a touchscreen
or as a compact, display-free sensor integrated into other electronic
devices.

## Why Wi-Fi Motion Detection?

Traditional infrared motion detectors rely on changes in thermal
radiation within their field of view. Cameras require visual access
to the monitored area.

OndaSense takes advantage of the wireless signals already surrounding us.

This opens up possibilities beyond conventional motion detection.

- **No additional sensing hardware** - Uses the ESP32's existing
  Wi-Fi radio to detect movement.

- **No direct line of sight required** - Movement can potentially
  be detected behind furniture, doors and other obstacles.

- **Concealed installation** - The device can be installed inside
  suitable non-metallic enclosures or integrated into existing equipment.

- **Detection through obstacles** - Under suitable conditions, Wi-Fi
  sensing can detect movement through walls and into adjacent rooms.

- **Privacy-friendly monitoring** - No images, video or audio recordings
  are necessary.

- **Independent of lighting conditions** - Works in daylight and
  complete darkness.

- **Independent of body heat** - Detection does not rely on temperature
  differences between people and their surroundings.

- **Local processing** - Motion detection operates without an internet
  connection or cloud-based processing.

- **Software-based integration** - Compatible ESP32-based devices
  can potentially gain motion detection capabilities through a
  firmware update alone.

## Potential Applications

- Monitoring your apartment while away from home.
- Detecting unexpected activity in an office or workshop.
- Monitoring garages, storage rooms and vacation properties.
- Observing room activity patterns throughout the day.
- Monitoring areas where video surveillance is undesirable.
- Concealed motion detection installations.
- Integration into clocks, displays and other electronic devices.
- Custom home automation and building monitoring systems.

## Features

- Real-time Wi-Fi motion detection.
- Standalone operation using a single ESP32.
- Optional color touchscreen display.
- Built-in web dashboard.
- Smartphone push notifications.
- Live movement visualization.
- Up to 31 days of activity history with CSV export.
- Adjustable detection sensitivity.
- Configurable motion confirmation.
- Selectable Lightweight or High Accuracy detection at build time.
- Configurable notification intervals and daily limits.
- Local operation without cloud dependency.
- Support for display-free installations.

Once programmed, OndaSense operates independently without requiring
a continuously running computer, dedicated server or second ESP32.

## How Does It Work?

Wi-Fi signals travel through a room along multiple paths. Some travel
directly from the router to the receiver, while others reflect off
walls, furniture and people.

When someone moves, these reflections change.

Using a technology called **Channel State Information (CSI)**,
the ESP32 can measure subtle variations in the wireless communication
channel that ordinary Wi-Fi signal strength indicators cannot reveal.

OndaSense continuously analyzes these variations to distinguish
between a relatively stable environment and one experiencing movement.

Your existing Wi-Fi router provides the signal source, while the
ESP32 performs the measurements, processing and motion detection.

All of this happens directly on the device.

## Can OndaSense Detect Movement Through Walls?

Under suitable conditions, yes.

Wi-Fi signals can travel through many common building materials.
Movement behind these obstacles can therefore produce detectable
changes in the wireless signal.

Depending on the installation, this may allow movement detection
through:

- Furniture
- Curtains
- Wooden doors
- Glass partitions
- Drywall
- Some brick and masonry walls

Detection through reinforced concrete, thick masonry and metallic
barriers is considerably more difficult.

Performance depends on construction materials, distance, signal
quality and the relative placement of the router and sensor.

OndaSense does not produce images or determine the exact location
of movement. Activity in adjacent rooms may also trigger detection
when it is not intended.

## Privacy

OndaSense is designed around local, camera-free motion detection.

The device does not capture images, record conversations or identify
individuals. It analyzes changes in the wireless environment associated
with movement.

No external server is required for motion detection, activity history
or local monitoring.

When smartphone notifications are enabled, notification messages
are transmitted to the configured notification service.

## Web Dashboard

The built-in web dashboard allows you to monitor and configure
OndaSense from a smartphone, tablet or computer connected to the
same local network.

No additional software installation is required.

The dashboard provides:

- Current motion status.
- Real-time movement graph.
- Time of the last detected movement.
- Most active hour of the day based on the past week.
- Historical activity graphs.
- Adjustable detection sensitivity.
- Calibration controls when Lightweight mode is configured.
- Smartphone notification testing.

### Activity History

Tap the left or right half of the graph to move to an earlier or later view.
The ranges wrap around at either end.

| View | Time per bar |
|------|--------------|
| Live | Live motion score |
| 15 min | 15 seconds for new data; stored data remains at 1 minute |
| 1 hour | 5 minutes |
| 6 hours | 15 minutes |
| 24 hours | 1 hour |
| 7 days | 6 hours |
| 31 days | 1 day |

History graphs show confirmed motion events. Zero-event bars indicate
monitored intervals without motion; buckets without usable data are
unavailable.

The 15-minute view keeps 15-second event counts in RAM and resets that detail
after reboot. Stored pre-reboot data remains visible at its one-minute
resolution.

Open **History storage** to export a CSV. Leave both dates blank for
all retained history or choose an inclusive local date range with the date pickers.
CSV timestamps use the configured `CSI_UTC_OFFSET_SECONDS` offset. Resetting
history requires confirmation and preserves device settings.

History starts once the device synchronizes its clock over Wi-Fi.
The touchscreen shows motion events and the live graph.

## Smartphone Notifications

Receive a notification on your smartphone when movement is detected,
even when you are away from home.

OndaSense supports [ntfy](https://ntfy.sh), a free and open-source
notification service.

When using the public ntfy service, no dedicated server, public
IP address or port forwarding is required.

Configurable notification intervals and daily limits help prevent
excessive alerts during periods of continuous activity.

Notifications are optional and can be enabled in `config.h`.

A built-in test button allows you to verify notification delivery.

Internet access is required when using the public notification service.

## Hardware Requirements

OndaSense supports two hardware configurations.

### With Touchscreen

The ESP32 Cheap Yellow Display (CYD) combines an ESP32 microcontroller
and a color touchscreen on a single development board.

This configuration is suitable for standalone monitoring stations
where local visualization and direct interaction are desirable.

The default hardware configuration uses the **ESP32-2432S028R**.

### Without Display

A compatible ESP32 development board can be used without a display
for a smaller, more discreet and potentially lower-cost installation.

This configuration is particularly suitable for compact enclosures,
embedded applications and integration into existing electronic devices.

Display support can be disabled in `config.h`.

Motion detection, activity history, the web dashboard and smartphone
notifications remain available without a display.

### Additional Requirements

- Standard 2.4 GHz Wi-Fi network.
- Suitable power supply.
- USB data cable and computer for initial programming.
- Smartphone, tablet or computer for accessing the web dashboard.
- Optional ntfy application for smartphone notifications.

## Installation

### 1. Prepare the Development Environment

Install [PlatformIO](https://platformio.org/).

### 2. Configure the Device

For a new installation, copy the example configuration file if you do not already have `config.h`.

```sh
cp -n config.example.h config.h
```

Edit `config.h` and configure the relevant settings:

- Wi-Fi network name and password.
- Local UTC offset.
- Device name.
- Display support.
- Screen timeout.
- Detection mode (`CSI_HIGH_ACCURACY_MODE`).
- Optional smartphone notifications.

Keep your personal configuration and credentials private.
Do not commit `config.h` to a public repository.

### 3. Build and Upload

**Upgrading an existing device?** The flash layout has changed. Follow the
[backup and installation guide](docs/history.md#upgrading-an-existing-device)
before uploading. The new history starts empty.

For a new 4 MiB ESP32 CYD or a device already using the factory layout, run

```sh
pio run -e cyd
pio run -e cyd -t upload --upload-port /dev/ttyUSB0
```

Replace `/dev/ttyUSB0` with the serial port of your device.

On a new device, OndaSense initializes blank history storage automatically.
After Wi-Fi and clock synchronization, the first history entry appears at
the next completed minute. See the [storage and recovery guide](docs/history.md)
if the device reports a storage error.

### Laptop sensor capture

Install the optional serial dependency with `python3 -m pip install pyserial`.
Capture detector evaluations over USB while sensing continues:

```sh
python3 tools/capture.py derived --port /dev/ttyUSB0 --out movement-trial
```

Type a movement label in the terminal whenever you change the trial. The tool
saves detector scores, thresholds, RSSI and every available model input to
`detector.csv`; `labels.csv` records labels against device time. Press Ctrl+C
to stop. Detector capture can also be enabled and disabled with serial
commands `V` and `v`.

Raw CSI capture is a separate mode and pauses motion detection while it runs:

```sh
python3 tools/capture.py raw --host http://ondasense.local --out raw-trial
```

It saves lossless framed records to `raw_csi.bin`, decoded packet metadata and
I/Q bytes to `raw_csi.csv`, and keyboard labels to `labels.csv`. Press Ctrl+C
to stop and resume sensing. The raw CSI API exposes
`POST /api/capture/raw/start`, `GET /api/capture/raw/next` and
`POST /api/capture/raw/stop`. A queue-drop count is reported during capture.
The decoder can also be run separately with
`python3 tools/capture.py decode raw-trial/raw_csi.bin`.

The two capture types use different transports: detector evaluations use USB
serial, and raw CSI uses the Wi-Fi API. Raw CSI capture over USB is not
currently supported.

### 4. Open the Dashboard

Once the device has connected to your Wi-Fi network, open:

**[http://ondasense.local](http://ondasense.local)** when using the example hostname.

Use the hostname in your own configuration or the IP address assigned to the device.

## Placement and Calibration

Device placement has a significant influence on detection performance.

For best results:

1. Place the ESP32 on a stable surface.
2. Start with the monitored area between the ESP32 and Wi-Fi router.
3. Keep the room still during calibration.
4. Wait until the detector displays **IDLE**.
5. Walk through the monitored area.
6. Verify that the status changes to **MOTION**.
7. Observe the detector while the room is empty.
8. Adjust sensitivity or reposition the device if necessary.

Experimenting with different positions can significantly improve
detection performance.

Recalibrate after relocating the device or making significant changes
to the room.

High Accuracy mode does not require calibration.

## Detection Settings

Threshold and confirmation settings can be adjusted through the web dashboard.
The detector is selected at build/configuration time with
`CSI_HIGH_ACCURACY_MODE`: `1` selects High Accuracy and `0` selects
Lightweight. Only the selected detector is compiled into the firmware.

| Setting | Description |
|---------|-------------|
| Threshold | Determines how large a signal change must be to qualify as movement. |
| Confirmations | Determines how many readings must agree before movement is reported. |
| Lightweight | Detection mode that uses room calibration. |
| High Accuracy | Detection mode that does not require manual room calibration. |

Higher sensitivity can detect smaller movements but may also increase
false detections.

## Touchscreen Operation

On supported touchscreen hardware:

- Tap the left or right half of the graph to move between live and historical views.
- Press and hold the screen for approximately one second to turn it off.
- Touch the screen again to wake it.

An optional screen saver can automatically turn off the display
after a period of inactivity and wake it when movement is detected.

## Limitations

Wi-Fi motion detection depends on signal conditions, device placement,
room layout and the surrounding environment.

- Detection performance varies between locations.
- Wireless network traffic can influence measurements.
- Environmental changes can cause false detections.
- A stationary person may remain undetected.
- The detector cannot distinguish between people, animals and
  other moving objects.
- The device cannot identify individuals or determine their
  exact position.
- Movement outside the intended monitoring area may affect readings.
- Detection through walls is dependent on installation conditions
  and is not guaranteed.

OndaSense detects movement. An IDLE status does not necessarily mean
that a room is unoccupied.

The device should be evaluated in its intended environment before
relying on notifications.

OndaSense is intended for supplementary monitoring and should not
replace a certified security or life-safety system.

## Technical Background

OndaSense is based on Wi-Fi Channel State Information (CSI)
available on supported ESP32 microcontrollers.

CSI provides more detailed information about the wireless communication
channel than conventional Received Signal Strength Indicator (RSSI)
measurements.

By analyzing variations across multiple Wi-Fi subcarriers, the firmware
can detect changes in the wireless environment associated with
physical movement.

Signal acquisition, processing, motion detection, visualization
and network communication are handled directly by the ESP32.

The project also includes tools for recording and analyzing detector
data, facilitating further experimentation, performance evaluation
and development of detection algorithms.

See [EXPERIMENTS.md](EXPERIMENTS.md) for additional technical
information, experimental procedures and known limitations.

## Customization and Integration

OndaSense provides a foundation for developing customized Wi-Fi
sensing applications using inexpensive, widely available hardware.

Potential extensions include:

- Integration into existing ESP32-based products.
- Custom embedded hardware and enclosures.
- Home and building automation.
- Alternative notification services.
- Centralized monitoring of multiple devices.
- Application-specific detection algorithms.
- Integration with existing monitoring and control systems.

For customized implementations, integration into existing systems
or related hardware and software development, feel free to
[get in touch](https://github.com/davidpty).

---

**David Lantsch**  
Independent Hardware & Software Developer  
Panama

[GitHub](https://github.com/davidpty)
