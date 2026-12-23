### Added
- A **Backup** tab, left of Config. Export every setting as a YAML file, or import one picked from your computer (replaces every setting and restarts).
- Node information export: the Backup tab downloads every node the server has heard as JSON, with its ID, long and short name, when it was last heard, and its public key.

### Changed
- Firmware updates have their own **Firmware** tab, right of Config. The "Install updates automatically" switch saves as soon as it is flipped, with no restart.
- The web page is sent in pieces, so it no longer breaks when it grows past 64 KB.
