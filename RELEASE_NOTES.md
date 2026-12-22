### Changed
- The System Monitor's Requests card shows one row per catch-up instead of one per channel. The wheel fills as each of the node's channels completes (hover it for the list), and the row shows how many channels are done, the channel being sent, and the message count. A catch-up ends when every channel is done or the node goes quiet for 2 minutes.

### Fixed
- `scripts/ota-push.sh` refuses to send a test build labelled older than the node's release, which auto-install would have replaced.
