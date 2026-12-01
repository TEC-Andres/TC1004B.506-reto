# Patches MySQL Connector Arduino 1.2.0 in .pio/libdeps before each build:
#  - Encrypt_SHA1::write() is missing its returns (UB that GCC rejects).
#  - The login packet lacks CLIENT_PLUGIN_AUTH, so MySQL 8.4 (default caching_sha2_password)
#    rejects it with error 1251. We declare mysql_native_password; the DB user must use that plugin.
#  - The server then sends an AuthSwitchRequest (new nonce) that the library can't answer; we answer it.
Import("env")
import pathlib

SRC = pathlib.Path(env.subst("$PROJECT_LIBDEPS_DIR"), env.subst("$PIOENV"), "MySQL Connector Arduino", "src")

AUTH_SWITCH = r'''  send_authentication_packet(user, password, db);
  read_packet();
  // AuthSwitchRequest: 0xFE, "mysql_native_password\0", 20-byte nonce
  if (get_packet_type() == 0xFE && packet_len >= 43 &&
      strcmp((char *)&buffer[5], "mysql_native_password") == 0) {
    memcpy(seed, &buffer[5 + 22], 20);
    byte reply[24] = {20, 0, 0, (byte)(buffer[3] + 1)};
    scramble_password(password, &reply[4]);
    client->write(reply, 24);
    client->flush();
    read_packet();
  }
'''

PATCHES = {
    "MySQL_Encrypt_Sha1.cpp": [
        ("  addUncounted(data);\n}", "  addUncounted(data);\n  return 1;\n}"),
        ("    write(data[i]);\n  }\n}", "    write(data[i]);\n  }\n  return length;\n}"),
    ],
    "MySQL_Packet.cpp": [
        ("  buffer[size_send+2] = byte(0x03);", "  buffer[size_send+2] = byte(0x0B); // + CLIENT_PLUGIN_AUTH"),
        ("  // Write packet size",
         '  memcpy((char *)&buffer[size_send], "mysql_native_password", 22);\n'
         "  size_send += 22;\n\n  // Write packet size"),
    ],
    "MySQL_Packet.h": [
        ("  private:\n    byte seed[20];", "    byte seed[20]; // public: MySQL_Connection answers AuthSwitchRequest"),
    ],
    "MySQL_Connection.cpp": [
        ("  send_authentication_packet(user, password, db);\n  read_packet();\n", AUTH_SWITCH),
    ],
}

for name, edits in PATCHES.items():
    f = SRC / name
    if not f.exists():
        continue
    src = f.read_text()
    fixed = src
    for old, new in edits:
        if new not in fixed:
            fixed = fixed.replace(old, new, 1)
    if fixed != src:
        f.write_text(fixed)
        print("Patched", f)
