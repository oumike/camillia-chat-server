#pragma once
// LoRa glue: channel table from settings, decrypted receive, encrypted send.
#include <Arduino.h>
#include "mesh_proto.h"
#include "settings.h"

constexpr int DISCOVERY_SLOT = SETTINGS_MAX_CHANNELS;   // CHANNEL_KEYS index of the camillia-cs channel
constexpr uint32_t PORT_CHAT_SERVER = 256;   // Meshtastic PRIVATE_APP

bool radioBegin(const Settings &s, uint32_t myNodeId);
// Decrypted packets only. A PKI packet (header channel 0) addressed to this
// node is decrypted with the sender's key from keyFor, which returns nullptr for
// a node whose NODEINFO has not been heard; it comes back with chanIdx -2. One
// that cannot be opened for want of a key is passed to onNoKey instead.
using PeerKeyFn = const uint8_t *(*)(uint32_t nodeId);
using NoKeyFn   = void (*)(uint32_t nodeId);
void radioSetPeerKeys(PeerKeyFn keyFor, NoKeyFn onNoKey);
bool radioPoll(MeshPacket &pkt);
// Called for every frame the radio receives, before radioPoll filters out what
// this node cannot read: the MQTT bridge publishes some of those too.
using HeardFn = void (*)(const MeshPacket &pkt);
void radioSetHeard(HeardFn fn);
// Put a frame on the air unchanged: hdr as given, cipher as received.
bool radioSendRaw(const MeshHdr &hdr, const uint8_t *cipher, size_t len);
// Store slot 0..chanCount-1 whose channel key has this hash, or -2.
int slotForHash(uint8_t hash);
// chanSlot -1 = discovery channel. hopLimit is both hop_limit and hop_start.
bool radioSend(uint32_t to, int chanSlot, uint8_t hopLimit, uint32_t portnum,
               const uint8_t *payload, size_t len);
// Send an already-encoded Meshtastic Data message.
bool radioSendData(uint32_t to, int chanSlot, uint8_t hopLimit, const uint8_t *data, size_t len);
// The same, PKI-encrypted to `to`, whose public key is toKey.
bool radioSendDataPki(uint32_t to, const uint8_t toKey[32], uint8_t hopLimit, const uint8_t *data,
                      size_t len);
uint8_t hopsTravelled(const MeshHdr &hdr);
// Store slot a decrypted packet belongs to: 0..chanCount-1, -1 for discovery, -2 if
// neither. The header's channel hash must match the key's channel too: the mesh
// layer also tries every key, which would file another channel sharing a key here.
int slotForPacket(const MeshPacket &pkt);

// Transmit duty-cycle limit for a region, in percent (100 = none).
uint8_t regionDutyPct(const char *region);
bool regionKnown(const char *region);
// settingsValidate plus the checks that need the radio tables (region, preset).
bool settingsValidateDevice(const Settings &s, char *err, size_t errCap);
