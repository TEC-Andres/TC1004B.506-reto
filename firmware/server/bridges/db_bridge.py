"""DH11 bridge - receives sensor readings from the NodeMCU and stores them in MySQL.

The NodeMCU speaks HTTP, not the MySQL protocol, so it POSTs its readings here
and this server inserts them into the DH11LOG table.

Connection values are read from the "Aiven IoT MySQL" entry of
../.vscode/settings.json (the same one SQLTools uses), so the password is not
copied into any other file.

Requires: pip install pymysql

Examples:
  python db_bridge.py                       (listens on 0.0.0.0:8080)
  python db_bridge.py --port 9000 --settings ../.vscode/settings.json

Endpoint:
  POST /Temperature   body: {"deviceId": 1, "temperature": 23.5, "humidity": 48.0}
                      -> 201 {"logID": <id>}   (logDate is set by the database, NOW())
"""
import argparse
import json
import pathlib
import socket
import sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

import pymysql

CONNECTION_NAME = "Aiven IoT MySQL"
DEFAULT_SETTINGS = pathlib.Path(__file__).resolve().parent.parent.parent / ".vscode" / "settings.json"

INSERT_SQL = (
    "INSERT INTO DH11LOG (logDate, deviceID, temperature, humidity) "
    "VALUES (NOW(), %s, %s, %s)"
)


def load_connection(settings_path):
    with open(settings_path, encoding="utf-8") as f:
        connections = json.load(f)["sqltools.connections"]
    for conn in connections:
        if conn["name"] == CONNECTION_NAME:
            return conn
    raise SystemExit(f'No connection named "{CONNECTION_NAME}" in {settings_path}')


def connect(conn):
    return pymysql.connect(
        host=conn["server"],
        port=conn["port"],
        user=conn["username"],
        password=conn["password"],
        database=conn["database"],
        connect_timeout=conn.get("connectionTimeout", 15),
        ssl={},
        autocommit=True,
    )


def make_handler(conn):
    class Handler(BaseHTTPRequestHandler):
        def do_POST(self):
            if self.path.rstrip("/") != "/Temperature":
                return self.send_json(404, {"error": "unknown endpoint"})

            try:
                length = int(self.headers.get("Content-Length", 0))
                data = json.loads(self.rfile.read(length) or b"{}")
                device_id = int(data["deviceId"])
                temperature = float(data["temperature"])
                humidity = float(data["humidity"])
            except (ValueError, TypeError, KeyError, json.JSONDecodeError) as e:
                return self.send_json(400, {"error": f"bad payload: {e}"})

            try:
                with connect(conn) as db, db.cursor() as cur:
                    cur.execute(INSERT_SQL, (device_id, temperature, humidity))
                    log_id = cur.lastrowid
            except pymysql.MySQLError as e:
                print(f"MySQL error: {e}", file=sys.stderr)
                return self.send_json(500, {"error": "database error"})

            print(f"Stored logID={log_id} device={device_id} t={temperature} h={humidity}")
            self.send_json(201, {"logID": log_id})

        def send_json(self, status, body):
            payload = json.dumps(body).encode("utf-8")
            self.send_response(status)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(payload)))
            self.end_headers()
            self.wfile.write(payload)

        def log_message(self, fmt, *args):
            print(f"{self.address_string()} {fmt % args}")

    return Handler


def main():
    parser = argparse.ArgumentParser(description="NodeMCU -> MySQL bridge for DH11LOG")
    parser.add_argument("--settings", type=pathlib.Path, default=DEFAULT_SETTINGS)
    parser.add_argument("--host", default="0.0.0.0")
    parser.add_argument("--port", type=int, default=8080)
    args = parser.parse_args()

    conn = load_connection(args.settings)
    server = ThreadingHTTPServer((args.host, args.port), make_handler(conn))
    print(f"Listening on http://{args.host}:{args.port}/Temperature")
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        try:
            s.connect(("10.255.255.255", 1))  # UDP connect sends nothing; just picks the outgoing interface
            print(f"ESP URL: http://{s.getsockname()[0]}:{args.port}/Temperature")
        except OSError:
            pass
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nStopped.")
    finally:
        server.server_close()


if __name__ == "__main__":
    main()
