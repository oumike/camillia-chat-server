# Web config: Backup and Firmware tabs

## Intent
Export/import of settings, plus a node-information export, get a tab of their own; firmware
updates get a tab of their own too. Exports download a file; import takes a file from the
desktop.

## Design (approved)
- Tabs: System Monitor · Messages · **Backup** · Config · **Firmware**. `#backup` / `#firmware`
  deep-link like the others.
- **Backup tab**
  - Settings card: "Export settings" downloads `camillia-cs-<short>.yaml` (existing
    `/export.yaml`, warning that it holds channel keys and passwords). "Import settings": file
    picker; the chosen file's name shows and "Import and restart" posts it to the existing
    `/import`. No paste box. An import error re-opens the Backup tab with the message.
  - Node information card: "Export nodes (JSON)" downloads `camillia-cs-<short>-nodes.json`
    from `GET /export-nodes.json`; no import. A line says how many nodes are known.
    Each node: `id` ("!xxxxxxxx"), `longName`, `shortName`, `lastHeardUnix` (null if the clock
    is unset), `lastHeardAgoSec`, `publicKey` (base64, null if unknown). Every node in the
    names table or the public-key table, most recently heard first. Streamed, not buffered.
- **Firmware tab**: the existing Firmware card. "Install updates automatically" saves on
  change through `POST /ota/auto` (live setting, no restart); Config's Save no longer reads it.
- Config tab loses the Backup and Firmware cards. The USB console's yaml-export/yaml-import
  are unchanged.

## Approaches
- Move the existing YAML export/import (picked): it already covers every setting.
- A new settings format: rejected, nothing gained.
- Node export as CSV: offered; the user picked JSON.

## Builder's calls
Node count = union of both tables. Last heard = the newer of the two tables' times.
