### Changed
- Replies to a broadcast DISCOVER now wait a random 1–12 seconds, depending on the radio preset. When several servers hear the same DISCOVER, their replies no longer collide on air. A DISCOVER addressed directly to this server is still answered immediately.
- A waiting DISCOVER reply no longer holds up message transfers to other nodes.
- Replies to a DISCOVER heard directly, with no relay in between, can now be relayed at least one hop. If the direct copy is lost, a nearby relay can still deliver the reply.
