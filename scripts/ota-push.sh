#!/bin/bash
# Build, sign and push this checkout's firmware to a chat server on the LAN,
# without cutting a release. The node verifies the signature exactly as it does
# for a release, so it needs the OTA signing key (camillia-mt's
# ota_signing_key.pem, never committed).
#
# Usage: scripts/ota-push.sh <host-or-ip> [env]
#   env defaults to the one the node reports (falls back to heltec-v4).
#   OTA_SIGNING_KEY_FILE overrides where the key is looked for.
#
# The build is labelled <VERSION>+dev.<commit>[.dirty.<time>]: newer than the release
# it was built from (so that release isn't auto-installed over it) and older
# than the next one (which replaces it as usual).

set -euo pipefail
cd "$(dirname "$0")/.."

HOST=${1:-}
ENV_NAME=${2:-}
if [[ -z "$HOST" ]]; then
    sed -n '2,13p' "$0" | sed 's/^# \{0,1\}//'
    exit 1
fi
BASE="http://${HOST}"

KEY=""
for k in "${OTA_SIGNING_KEY_FILE:-}" ota_signing_key.pem ../camillia-mt/ota_signing_key.pem; do
    if [[ -n "$k" && -s "$k" ]]; then KEY=$k; break; fi
done
if [[ -z "$KEY" ]]; then
    echo "Error: ota_signing_key.pem not found (here, ../camillia-mt, or \$OTA_SIGNING_KEY_FILE)." >&2
    exit 1
fi
key_pub=$(openssl ec -in "$KEY" -pubout 2>/dev/null | grep -v -- '-----' | tr -d '\n')
baked_pub=$(grep -o '"[A-Za-z0-9+/=]\+' src/ota_signing_pubkey.h | tr -d '"' | tr -d '\n')
if [[ -z "$key_pub" || "$key_pub" != "$baked_pub" ]]; then
    echo "Error: $KEY does not match src/ota_signing_pubkey.h." >&2
    exit 1
fi

json_field() { python3 -c "import json,sys; v=json.load(sys.stdin).get('$1'); print('' if v is None else v)"; }

echo "Checking ${HOST}..."
if ! ota=$(curl -fsS --max-time 8 "${BASE}/ota"); then
    echo "Error: ${BASE}/ota did not answer. Is the node on WiFi at that address?" >&2
    exit 1
fi
if [[ "$(json_field supported <<<"$ota")" != "True" ]]; then
    echo "Error: the node's flash layout can't take OTA updates; flash a release image over USB once." >&2
    exit 1
fi
node_env=$(json_field env <<<"$ota")
if [[ -z "$ENV_NAME" ]]; then ENV_NAME=${node_env:-heltec-v4}; fi
if [[ -n "$node_env" && "$node_env" != "$ENV_NAME" ]]; then
    echo "Error: the node runs the ${node_env} build, not ${ENV_NAME}." >&2
    exit 1
fi
echo "Node runs v$(json_field current <<<"$ota") (${ENV_NAME})."

base=$(tr -d '[:space:]' < VERSION)
base=${base#v}
# A dev build older than a release on the node would be replaced by auto-install.
for rel in "$(json_field current <<<"$ota")" "$(json_field latest <<<"$ota")"; do
    rel=${rel#v}
    rel=${rel%%[+-]*}
    if [[ -n "$rel" && "$(printf '%s\n%s\n' "$rel" "$base" | sort -V | head -1)" != "$rel" ]]; then
        echo "Error: VERSION is v${base} but the node knows v${rel}. Pull the latest release commit first." >&2
        exit 1
    fi
done
label="${base}+dev.$(git rev-parse --short HEAD)"
# Uncommitted builds get a timestamp so each push is told apart from the last.
if [[ -n "$(git status --porcelain --untracked-files=no)" ]]; then label+=".dirty.$(date +%m%d%H%M%S)"; fi

if [[ -x "$HOME/.platformio/penv/bin/pio" ]]; then PIO="$HOME/.platformio/penv/bin/pio"; else PIO=pio; fi
core_dir="${PLATFORMIO_CORE_DIR:-$HOME/.platformio}"
case "$ENV_NAME" in p4-amoled-*) core_dir="${CAMILLIA_P4_PIO_CORE_DIR:-${core_dir}-p4}" ;; esac

echo "Building ${ENV_NAME} as v${label}..."
CS_VERSION_OVERRIDE="$label" PLATFORMIO_CORE_DIR="$core_dir" "$PIO" run -e "$ENV_NAME" | tail -1
BIN=".pio/build/${ENV_NAME}/firmware.bin"

SIG=$(mktemp "${TMPDIR:-/tmp}/cs-ota-sig.XXXXXX")
RESP=$(mktemp "${TMPDIR:-/tmp}/cs-ota-resp.XXXXXX")
trap 'rm -f "$SIG" "$RESP"' EXIT
openssl dgst -sha256 -sign "$KEY" -out "$SIG" "$BIN"
sighex=$(xxd -p "$SIG" | tr -d '\n')

echo "Uploading $(( $(wc -c < "$BIN") / 1024 )) KB..."
code=$(curl -sS --progress-bar --max-time 300 -F "image=@${BIN};type=application/octet-stream" \
        "${BASE}/ota/upload?sig=${sighex}" -o "$RESP" -w '%{http_code}' || true)
if [[ "$code" != "200" ]]; then
    echo "Error: upload failed (HTTP ${code:-none}): $(cat "$RESP")" >&2
    exit 1
fi

echo -n "Installed; waiting for the node to restart"
# It restarts a few seconds after answering: wait until it drops off first.
for _ in $(seq 1 20); do
    curl -fsS --max-time 2 "${BASE}/ota" >/dev/null 2>&1 || break
    sleep 1
    echo -n "."
done
for _ in $(seq 1 45); do
    sleep 2
    echo -n "."
    now=$(curl -fsS --max-time 3 "${BASE}/ota" 2>/dev/null | json_field current 2>/dev/null || true)
    if [[ "$now" == "$label" ]]; then
        echo
        echo "Done: ${HOST} is running v${label}."
        exit 0
    fi
done
echo
echo "Error: the node did not come back reporting v${label} within 90 s." >&2
exit 1
