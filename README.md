<!--
SPDX-FileCopyrightText: 2024 DESY and the Constellarion authors
SPDX-License-Identifier: CC-BY-4.0
-->

# Constellation CMDP Library for Microcontrollers

This is a repo with an implementation of the CMDP protocol for the ESP8266 microcontroller. The project is built using
PlatformIO:

```
$ pip install platformio

# Install dependencies
$ pio lib install hideakitai/DebugLog
$ pio lib install hideakitai/MsgPack
$ pio lib install arduino-libraries/NTPClient

# Build the project
$ pio run

# Attach to serial port to see debug messages:
$ pio device monitor -b 115200
```

A subscriber python script is provided as `test_sub.py`, but any CMDPv1-compliant client should be able to subscribe and
receive log messages.