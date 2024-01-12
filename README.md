<!--
SPDX-FileCopyrightText: 2024 DESY and the Constellarion authors
SPDX-License-Identifier: CC-BY-4.0
-->

# Constellation CMDP Library for Microcontrollers

This is a repo with an implementation of the CMDP protocol for the ESP8266 microcontroller. Since there is no full
implementation of the ZMQ library available for microcontroller platforms, this code implements a simplified version of the
ZMTP 3.0 protocol for PUB sockets "manually".

The repo is structured as follows:

* `src/` contains the main executable, an example of how to use the library
* `lib/CMDPPublisher` contains the main library
* `platformio.ini` contains the build parameters and platform description (here: ESP8266)

The project is built using PlatformIO:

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

Before compilation, the desired wifi credentials have to be added to the main program:

```diff
diff --git a/src/main.cpp b/src/main.cpp
index febe1b1..46f9692 100644
--- a/src/main.cpp
+++ b/src/main.cpp
@@ -9,6 +9,12 @@
 #include <WiFiUdp.h>
 #include <CMDPPublisher.h>
 
+#ifndef STASSID
+#define STASSID "MyWiFiSSID"
+#define STAPSK "my-cleartext-password"
+#endif
+
+
 const char* ssid = STASSID;
 const char* password = STAPSK;
```
