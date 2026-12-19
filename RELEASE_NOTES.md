### New
- Monitor Global: the server can listen to camillia-mt's internet Global chat over its home WiFi connection and keep those text messages in their own history, separate from your configured channels. It is on by default and can be turned off with the **Monitor Global** toggle on the MQTT card or `mqtt.globalMonitor` in the YAML config.
- Global is listen-only. The server never sends anything to Global and does not serve Global history to nodes over LoRa. It also does not use the MQTT broker setting.
- Global messages appear under **Global** in the web page's Messages list, in the Storage counts and on the device's screen. They can be cleared like any channel, and the sender filter applies to them.
- The web status page shows Global's connection state ("off", "no wifi", "connecting" or "connected") and how many messages it has received and decrypted.
