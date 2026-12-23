# Cancel tells the node — design

## Why

**Cancel** on the Requests card (v1.3.0) only clears the server's side: the
node's queued requests are dropped and a reply in progress stops. The node is
never told, so it keeps asking for its remaining channels, retrying each
unanswered request once, and any request that arrives after the cancel starts a
new catch-up. A cancel should stop the node asking.

## Goals

- A cancelled node stops sending requests for that catch-up at once.
- A lost CANCEL, or requests already on the air, do not restart the catch-up.
- The node's owner sees that the server cancelled it.

Non-goals: stopping future catch-ups. The node resumes on its normal schedule
(the next automatic catch-up 15 minutes later; Check now still works), as
the README already promises ("a node that asks again starts a new catch-up").

Anti-goal: breaking older nodes or servers. Neither may misbehave on meeting
the other.

## Approaches

1. **New `CANCEL` message on the discovery channel (picked).** Every node
   holds the discovery key whatever its channels, and the server can address
   a node it has no current request from. Older nodes drop unknown types
   (`peekType` rejects them).
2. A `CANCELLED` flag on an empty `BATCH`. Rejected: a BATCH is per channel
   and only accepted on the channel the node is waiting on, so it cannot
   reach a node between requests; older nodes would read it as "channel done"
   and move on to the next channel.
3. Server-side refusal only (ignore the node for a while). Rejected: the node
   cannot tell a refusal from a lost reply, so it retries and reports the
   server unreachable.

## Design

**Protocol (§4.3):** `0x05 CANCEL`, server → node (unicast), discovery
channel, empty body (2 bytes). Hop limit: the hops the node's last request
travelled, else the server's max hops.

**Server:**
- `cancelNode(node, nowMs)` drops the node's queue and transfer as before,
  queues a CANCEL to it and opens a 2-minute window for it.
- A REQUEST from that node inside the window is not queued and emits no
  request event; the server sends CANCEL again (once per request; repeats
  queued for one node collapse into one).
- CANCELs go out before announces and batches, after the packet gap.

**Node (camillia-mt):** a CANCEL from its own server while a catch-up is under
way (a round active or a reply awaited) ends the round: nothing more is sent,
the next automatic round is due 15 minutes later, and the live feed shows
"Chat server X cancelled the catch-up". A CANCEL at any other time, or from
another node, is ignored. It counts as the server being reachable.

Left to the builder: the cancel table size (a handful of nodes), exact live
feed colour.
