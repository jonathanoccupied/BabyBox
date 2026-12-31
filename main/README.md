# Device startup

ESP-IDF calls `app_main` once. Establish the boot probe, NVS, Vibe Mode entry support and UI bundle, then initialize display, screen mirroring, GSP and the controller. Only the opaque UI and controller handles are retained. Once the native interface is live, app_link reads the saved station settings through app_config, connects to Wi-Fi and enables the HTTPS family library. If the local pairing header is absent, it builds with no networking.

If the bundle or the panel fails to initialize, leave the recovery RPC available. The application never erases NVS or writes firmware. Component versions and the local BSP override are in `idf_component.yml`.
