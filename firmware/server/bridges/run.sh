#!/usr/bin/env bash
# Sets up and starts the NodeMCU -> Aiven MySQL bridge (db_bridge.py).
# Usage: ./run.sh [--port 8080] [--settings path]   (args are passed to db_bridge.py)
set -euo pipefail
cd "$(dirname "$0")"

PORT=8080
args=("$@")
for ((i = 0; i < ${#args[@]}; i++)); do
  [[ ${args[i]} == --port ]] && PORT=${args[i + 1]:-8080}
done

# 1. Python
PY=$(command -v python3 || command -v python || command -v py || true)
[[ -z $PY ]] && { echo "Python 3 not found. Install it first." >&2; exit 1; }

# 2. Virtualenv + pymysql
if [[ ! -d .venv ]]; then
  echo "Creating .venv..."
  "$PY" -m venv .venv
fi
VPY=.venv/bin/python
[[ -x .venv/Scripts/python.exe ]] && VPY=.venv/Scripts/python.exe
"$VPY" -c "import pymysql" 2>/dev/null || "$VPY" -m pip install --quiet pymysql

# 3. Aiven credentials (SQLTools connection in the repo's .vscode/settings.json)
SETTINGS=../../.vscode/settings.json
if [[ " $* " != *" --settings "* ]] && ! grep -q '"Aiven IoT MySQL"' "$SETTINGS" 2>/dev/null; then
  echo "Missing \"Aiven IoT MySQL\" connection in $SETTINGS (SQLTools). Add it or pass --settings." >&2
  exit 1
fi

# 4. Windows firewall: let the ESP reach this port (needs an admin shell the first time)
if command -v netsh >/dev/null; then
  if ! netsh advfirewall firewall show rule name="db_bridge $PORT" >/dev/null 2>&1; then
    netsh advfirewall firewall add rule name="db_bridge $PORT" dir=in action=allow protocol=TCP localport="$PORT" >/dev/null 2>&1 \
      || echo "WARNING: could not add firewall rule for port $PORT (run once as admin, or accept the Windows prompt)." >&2
  fi
fi

# 5. Point the sketch at this machine's IP (ESP must be on the same WiFi as this PC, see include/secrets.h)
IP=$("$VPY" -c 'import socket;s=socket.socket(2,2);s.connect(("10.255.255.255",1));print(s.getsockname()[0])' 2>/dev/null || true)
SKETCH=../test/parte3.cpp
if [[ -n $IP && -f $SKETCH ]] && ! grep -q "http://$IP:$PORT/" "$SKETCH"; then
  sed -i -E "s#http://[0-9.]+:[0-9]+/Temperature#http://$IP:$PORT/Temperature#" "$SKETCH"
  echo "Updated $SKETCH URL to http://$IP:$PORT/Temperature -> re-upload: pio run -e parte3 -t upload" >&2
fi

# 6. Run
exec "$VPY" db_bridge.py "$@"
