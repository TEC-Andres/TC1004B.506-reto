import { randomBytes, randomUUID } from "node:crypto";
import mysql, { type FieldPacket, type RowDataPacket } from "mysql2/promise";
import { hashContrasena, type CuentaConHash, type Cuentas, type Rol } from "./auth.js";
import { borrarFoto, subirFoto, type Extension } from "./fotos.js";

// ToolNest on Aiven MySQL: the same database the ESP-NOW master writes to every 3 s.
// Created on first use so it reads .env after index.ts runs dotenv.config().
let pool: mysql.Pool | undefined;
const conectar = () => mysql.createPool({
  host: process.env.TOOLNEST_DB_HOST,
  port: Number(process.env.TOOLNEST_DB_PORT),
  user: process.env.TOOLNEST_DB_USER,
  password: process.env.TOOLNEST_DB_PASSWORD,
  database: process.env.TOOLNEST_DB_NAME ?? "ToolNest",
  // shortcut: encrypted but the Aiven CA isn't verified; pass its ca.pem here to verify the server
  ssl: { rejectUnauthorized: false },
  timezone: "Z", // TIMESTAMP columns are UTC; JSON gets ISO strings
  decimalNumbers: true, // valorNumerico as a number, not a string
  connectionLimit: 4,
  // tinyint(1) flags (estaBloqueada, ...) as booleans
  typeCast: (field, next) => (field.type === "TINY" && field.length === 1 ? field.string() === "1" : next()),
});

// endpoint (frontend/src/lib/api.ts ENDPOINTS) -> table, and the newest-first column for log tables.
// Only these names ever reach SQL, so the URL can't inject a table name.
export const TABLAS: Record<string, { tabla: string; fecha?: string }> = {
  objetos: { tabla: "Objeto" },
  usuarios: { tabla: "Usuario" },
  equipos: { tabla: "Equipo" },
  cajas: { tabla: "Caja" },
  rfid: { tabla: "RFID" },
  controladores: { tabla: "Controladores" },
  sensores: { tabla: "Sensores" },
  actuadores: { tabla: "Actuadores" },
  "etiquetas-herramienta": { tabla: "EtiquetasHerramienta" },
  "permisos-acceso": { tabla: "PermisosAcceso" },
  "lecturas-sensores": { tabla: "LecturasSensores", fecha: "fechaYHora" },
  "eventos-inventario": { tabla: "EventosInventario", fecha: "fechaYHora" },
  accesos: { tabla: "Accesos", fecha: "fechaYHora" },
  "eventos-actuadores": { tabla: "EventosActuadores", fecha: "fechaYHora" },
  historial: { tabla: "Historial", fecha: "fechaYHoraDeCambio" },
  "consultas-ia": { tabla: "ConsultasIA", fecha: "fechaDeConsulta" },
};

// shortcut: log tables return only the newest rows (the master adds ~2 per 3 s); page with ?limit if needed
const LIMITE = 1000;
const LIMITE_MAXIMO = 10000;

const ACTIVO = new Set(["activo", "activado"]);
const NUNCA = new Set(["hashContrasena"]); // never leaves the backend

// ?? = identifier (escaped as `name`), ? = value; mysql2 fills both from the array.
const SQL_TABLA = `
  SELECT *
  FROM ??`;

const SQL_TABLA_RECIENTES = `
  SELECT *
  FROM ??
  ORDER BY ?? DESC
  LIMIT ?`;

export async function leerTabla(endpoint: string, limite = LIMITE) {
  const t = TABLAS[endpoint];
  if (!t) return null;

  const filas = Math.max(1, Math.min(Math.floor(limite), LIMITE_MAXIMO));
  const [sql, valores] = t.fecha
    ? [SQL_TABLA_RECIENTES, [t.tabla, t.fecha, filas]]
    : [SQL_TABLA, [t.tabla]];

  pool ??= conectar();
  const [rows]: [RowDataPacket[], FieldPacket[]] = await pool.query(sql, valores);

  return rows.map((row) => {
    const out: Record<string, unknown> = {};
    for (const [k, v] of Object.entries(row)) {
      if (NUNCA.has(k)) continue;
      if (k === "estatus" && typeof v === "string") out[k] = ACTIVO.has(v.toLowerCase());
      else if (v && typeof v === "object" && "x" in v && "y" in v) out[k] = `${v.x}, ${v.y}`; // POINT
      else out[k] = v;
    }
    return out;
  });
}

// Creates the user, their card, permission on their team's boxes and photo together.
export async function crearUsuario(
  { nombre, tarjetaID, equipoID, rol, contrasena, foto }: {
    nombre: string; tarjetaID: string; equipoID: string; rol: Rol; contrasena?: string;
    foto: { bytes: Buffer; ext: Extension };
  },
): Promise<{ idUsuario: string } | "sin-equipo" | "tarjeta-ocupada"> {
  pool ??= conectar();
  const [equipo] = await pool.query<RowDataPacket[]>("SELECT 1 FROM Equipo WHERE equipoID = ?", [equipoID]);
  if (!equipo.length) return "sin-equipo";

  const idUsuario = randomUUID();
  const archivo = `${idUsuario}.${foto.ext}`;
  await subirFoto(archivo, foto.bytes, foto.ext);

  let db: mysql.PoolConnection | undefined;
  try {
    db = await pool.getConnection();
    await db.beginTransaction();
    // Without a password: a random hash that nothing can match (box access only).
    const hash = contrasena ? await hashContrasena(idUsuario, contrasena) : randomBytes(32);
    await db.query(
      "INSERT INTO Usuario (idUsuario, nombreDeUsuario, hashContrasena, fotoDePerfil, rol) VALUES (?, ?, ?, ?, ?)",
      [idUsuario, nombre, hash, `/api/fotos/${archivo}`, rol],
    );
    await db.query("INSERT INTO RFID (tarjetaID, idUsuario) VALUES (?, ?)", [tarjetaID, idUsuario]);
    await db.query(
      "INSERT INTO PermisosAcceso (idUsuario, cajaID, tienePermiso) SELECT ?, cajaID, TRUE FROM Caja WHERE equipoID = ?",
      [idUsuario, equipoID],
    );
    await db.commit();
    return { idUsuario };
  } catch (e) {
    await db?.rollback().catch(() => {});
    await borrarFoto(archivo).catch((err) => console.error(`Foto huérfana ${archivo}:`, err));
    if ((e as { code?: string }).code === "ER_DUP_ENTRY") return "tarjeta-ocupada";
    throw e;
  } finally {
    db?.release();
  }
}

// A tag the boxes read but nobody registered: creates its object (only the common name) and the tag.
export async function crearEtiqueta(epc: string, nombre: string): Promise<{ objetoID: number } | "ocupada"> {
  pool ??= conectar();
  const db = await pool.getConnection();
  try {
    await db.beginTransaction();
    const [objeto] = await db.query<mysql.ResultSetHeader>("INSERT INTO Objeto (nombreDeObjeto) VALUES (?)", [nombre]);
    await db.query("INSERT INTO EtiquetasHerramienta (epc, objetoID) VALUES (?, ?)", [epc, objeto.insertId]);
    await db.commit();
    return { objetoID: objeto.insertId };
  } catch (e) {
    await db.rollback().catch(() => {});
    if ((e as { code?: string }).code === "ER_DUP_ENTRY") return "ocupada";
    throw e;
  } finally {
    db.release();
  }
}

const SQL_CUENTA = "SELECT u.idUsuario, u.nombreDeUsuario AS nombre, u.rol, u.fotoDePerfil AS foto, u.hashContrasena AS hash";

async function consultar<T>(sql: string, valores: unknown[]) {
  pool ??= conectar();
  const [filas] = await pool.query<RowDataPacket[]>(sql, valores);
  return filas as T[];
}

export const cuentas: Cuentas = {
  porNombre: (nombre) => consultar<CuentaConHash>(`${SQL_CUENTA} FROM Usuario u WHERE u.nombreDeUsuario = ?`, [nombre]),
  porId: async (id) => (await consultar<CuentaConHash>(`${SQL_CUENTA} FROM Usuario u WHERE u.idUsuario = ?`, [id]))[0] ?? null,
  guardar: async (id, { rol, hash }) => {
    // COALESCE keeps the columns that aren't being changed
    await consultar("UPDATE Usuario SET rol = COALESCE(?, rol), hashContrasena = COALESCE(?, hashContrasena) WHERE idUsuario = ?", [rol ?? null, hash ?? null, id]);
  },
};

// Deactivating turns off the person's cards (the boxes only accept 'activo') and swaps the
// password for random bytes, which ends their sessions. Reactivating turns the cards back on;
// web login needs a new password from an admin. false if the user doesn't exist.
export async function cambiarEstatus(idUsuario: string, activo: boolean) {
  pool ??= conectar();
  const db = await pool.getConnection();
  try {
    await db.beginTransaction();
    const [u] = await db.query<RowDataPacket[]>("SELECT 1 FROM Usuario WHERE idUsuario = ? FOR UPDATE", [idUsuario]);
    if (!u.length) {
      await db.rollback();
      return false;
    }
    await db.query("UPDATE RFID SET estatus = ? WHERE idUsuario = ?", [activo ? "activo" : "inactivo", idUsuario]);
    if (!activo) await db.query("UPDATE Usuario SET hashContrasena = ? WHERE idUsuario = ?", [randomBytes(32), idUsuario]);
    await db.commit();
    return true;
  } catch (e) {
    await db.rollback().catch(() => {});
    throw e;
  } finally {
    db.release();
  }
}

// For the `npm run admin` script.
export async function guardarAdmin(nombre: string, contrasena: string) {
  const existentes = await cuentas.porNombre(nombre);
  if (existentes.length > 1) throw new Error(`Hay ${existentes.length} usuarios llamados ${nombre}; renombra uno primero.`);
  const id = existentes[0]?.idUsuario ?? randomUUID();
  const hash = await hashContrasena(id, contrasena);
  if (existentes.length) {
    await consultar("UPDATE Usuario SET rol = 'admin', hashContrasena = ? WHERE idUsuario = ?", [hash, id]);
    return `${existentes[0].nombre} ahora es admin y tiene la nueva contraseña.`;
  }
  await consultar("INSERT INTO Usuario (idUsuario, nombreDeUsuario, hashContrasena, rol) VALUES (?, ?, ?, 'admin')", [id, nombre, hash]);
  return `Admin ${nombre} creado.`;
}

// Replaces someone's profile picture or banner. A new file name each time, so no browser shows the old one.
export async function cambiarFoto(idUsuario: string, foto: { bytes: Buffer; ext: Extension }, columna: "fotoDePerfil" | "portada" = "fotoDePerfil") {
  const archivo = `${randomUUID()}.${foto.ext}`;
  const [antes] = await consultar<{ foto: string | null }>("SELECT ?? AS foto FROM Usuario WHERE idUsuario = ?", [columna, idUsuario]);
  await subirFoto(archivo, foto.bytes, foto.ext);
  try {
    await consultar("UPDATE Usuario SET ?? = ? WHERE idUsuario = ?", [columna, `/api/fotos/${archivo}`, idUsuario]);
  } catch (e) {
    await borrarFoto(archivo).catch((err) => console.error(`Foto huérfana ${archivo}:`, err));
    throw e;
  }
  // only files this app uploaded; the new picture is already saved, so a failure here is just logged
  const vieja = antes?.foto?.match(/^\/api\/fotos\/([0-9a-f-]{36}\.(?:jpg|png|webp))$/)?.[1];
  if (vieja) await borrarFoto(vieja).catch((err) => console.error(`Foto huérfana ${vieja}:`, err));
}

// What the dashboard polls every second: it reloads the tables only when this changes.
// enLinea is computed with the DB's clock: a box is on while its readings keep arriving
// (the master stores them every 3 s, so 13 s = three missed rounds).
const SQL_PULSO = `
  SELECT c.cajaID, COUNT(l.sensorID) > 0 AS enLinea,
    (SELECT MAX(fechaYHora) FROM LecturasSensores) AS lecturas,
    (SELECT MAX(fechaYHora) FROM Accesos) AS accesos,
    (SELECT MAX(fechaYHora) FROM EventosInventario) AS inventario,
    (SELECT MAX(fechaYHora) FROM EventosActuadores) AS actuadores
  FROM Caja c
  LEFT JOIN Controladores k ON k.cajaID = c.cajaID
  LEFT JOIN Sensores s ON s.controladorID = k.controladorID
  LEFT JOIN LecturasSensores l ON l.sensorID = s.sensorID AND l.fechaYHora >= NOW() - INTERVAL 13 sECOND
  GROUP BY c.cajaID`;

export async function leerPulso() {
  pool ??= conectar();
  const [filas] = await pool.query<RowDataPacket[]>(SQL_PULSO);
  const f = filas[0];
  return {
    ultimo: f ? [f.lecturas, f.accesos, f.inventario, f.actuadores].map(String).join("|") : "",
    enLinea: Object.fromEntries(filas.map((r) => [String(r.cajaID), Boolean(r.enLinea)])),
  };
}
