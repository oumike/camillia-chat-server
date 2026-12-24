### Changed
- Cancelling a catch-up on the Requests card now also sends the node a message telling it to stop asking. Older camillia-mt releases ignore this message and stop after one unanswered retry.
- For 2 minutes after a cancel, any request from that node gets another stop message instead of a reply. After that, the node's next request starts a new catch-up.

### New
- The activity log shows a "CANCEL sent" entry each time a stop message goes out to a node.
