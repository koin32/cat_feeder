# Cat Feeder

![Cat Feeder](cat_feeder.png)

Firmware for ESP8266 that controls a pump for dispensing cat food via MQTT.  
Integration with Home Assistant through MQTT Discovery.

## Features

- **Captive Portal** - Configure WiFi and MQTT through a web interface on your phone
- **MQTT Control** - Turn pump on/off through Home Assistant
- **MQTT Discovery** - Automatic device detection in Home Assistant
- **Autonomous Operation** - Pump runs continuously when no MQTT commands are received

## Wiring Diagram

| Component | GPIO | NodeMCU Pin |
|-----------|------|-------------|
| Pump (relay/MOSFET) | GPIO12 | D6 |
| Status LED | GPIO2 | D4 |

## ESP-IDF Installation (ESP8266 RTOS SDK)

```bash
# Install dependencies (Ubuntu/Debian)
sudo apt-get install git wget flex bison gperf python3 python3-pip \
  python3-venv cmake ninja-build ccache libffi-dev libssl-dev \
  dfu-util libusb-1.0-0

# Clone ESP-IDF
mkdir -p ~/esp
cd ~/esp
git clone --recursive https://github.com/espressif/ESP8266_RTOS_SDK.git

# Install tools
cd ~/esp/ESP8266_RTOS_SDK
./install.sh
```

## Building and Flashing

```bash
# 1. Activate ESP-IDF environment (each time you open a terminal)
. ~/esp/ESP8266_RTOS_SDK/export.sh

# 2. Build the project
cd ~/cat_feeder
idf.py build

# 3. Erase flash (recommended before first flash)
esptool.py --port /dev/ttyUSB0 erase_flash

# 4. Flash and monitor
idf.py -p /dev/ttyUSB0 flash monitor
```

## Initial Setup

1. Flash the device
2. Connect to WiFi network **CatFeeder-Setup** (no password)
3. Configuration page will open automatically
4. Select your home WiFi network and enter password
5. Enter MQTT broker settings:
   - **IP address** (e.g. `192.168.1.18`)
   - **Port** (default `1883`)
   - **Username** (optional)
   - **Password** (optional)
6. Click **Connect**
7. Device will restart and connect to WiFi

## MQTT Topics

| Topic | Direction | Description |
|-------|-----------|-------------|
| `cat_feeder/pump/set` | Incoming | Pump command: `ON` / `OFF` |
| `cat_feeder/pump/state` | Outgoing | Pump state: `ON` / `OFF` |

## Home Assistant

The device is automatically registered as a `switch` through MQTT Discovery.  
After connection, a **Cat Feeder** switch will appear in Home Assistant.

### Automation Example

```yaml
automation:
  - alias: "Feed the cat"
    trigger:
      platform: time
      at: "08:00:00"
    action:
      - service: switch.turn_on
        target:
          entity_id: switch.cat_feeder_pump
      - delay: 5
      - service: switch.turn_off
        target:
          entity_id: switch.cat_feeder_pump
```

## Project Structure

```
cat_feeder/
├── CMakeLists.txt           # Root CMake file
├── partitions.csv           # Partition table
├── sdkconfig.defaults       # Default configuration
└── main/
    ├── CMakeLists.txt       # Component CMake file
    ├── Kconfig.projbuild    # Configuration menu
    ├── main.c               # Entry point
    ├── wifi_manager.c/h     # WiFi management
    ├── mqtt_handler.c/h     # MQTT handler
    ├── pump_control.c/h     # Pump control
    └── captive_portal.c/h   # Configuration web interface
```

## Factory Reset

To clear WiFi credentials, use `esptool.py`:

```bash
esptool.py --port /dev/ttyUSB0 erase_flash
```

## Technical Details

- **Microcontroller**: ESP8266 (NodeMCU, Wemos D1, etc.)
- **Framework**: ESP8266 RTOS SDK v3.4
- **FreeRTOS Tick Rate**: 1000 Hz
- **MQTT Version**: 3.1.1
- **WiFi Security**: WPA2-PSK
