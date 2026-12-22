# System Monitor: Requests card

## Intent
See, from the web dashboard, which nodes are syncing from the server right now and how the
last 50 requests went: node name, date/time, and a pie wheel of reply progress.

## Design (approved)
- New **Requests** card on the System Monitor tab, under Overview, refreshed every 2 s while
  the tab is open, fed by `GET /requests`.
- **Active**: the transfer being sent plus everything queued. Pie = packets sent / packets in
  the reply. Queued ones show an empty wheel and their place in line. A note shows when
  replies are held by the airtime limit.
- **Last 50** (newest first, RAM only, lost on reboot): node, date/time received, channel,
  messages/packets, and a wheel of where it ended: done (full green), or stopped early
  (red): a packet send failed, replaced by a newer request from the same node, channel
  cleared, or dropped because the queue was full.

## How
- `CsServer` gives each queued REQUEST an id and reports its life through a
  `ServerConfig::onRequest` callback (queued / replaced / dropped / started / cleared);
  `Outgoing::reqId` ties each BATCH packet to its request.
- `RequestLog` (pure C++, `request_log.*`) keeps the active list and a 50-entry history ring,
  timestamps supplied by the caller; `requestJson()` writes one entry.
- `main.cpp` wires the callback, reports each packet's send result, and builds `/requests`.

## Approaches considered
- Reuse `ActivityLog`: it records separate events, not one request's life; rejected.
- Track in `main.cpp` alone from packets: it can't see replacement or queue order; rejected.
- Callback from `CsServer` into a separate log (chosen): server stays pure, log is testable.

## Non-goals
Persisting history across reboots; the device's own status screen.
