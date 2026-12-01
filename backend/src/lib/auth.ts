// Sign in with name + password, or name + card tap on a box. The session is a signed,
// expiring, HttpOnly cookie that only says who you are: the role is read from the database
// on every request. Roles: "admin" can write, "usuario" can only read.
// Scripts can send ADMIN_API_KEY in the x-admin-key header; it also signs the cookies.
// Database access comes in as `Cuentas`, so this file can be tested without one.
import { createHash, createHmac, scrypt, timingSafeEqual } from "node:crypto";
import type { Request, RequestHandler, Response } from "express";

export const ROLES = ["admin", "usuario"] as const;
export type Rol = (typeof ROLES)[number];
export type Cuenta = { idUsuario: string; nombre: string; rol: Rol; foto: string | null };

export type CuentaConHash = Cuenta & { hash: Buffer };

export type Cuentas = {
  porNombre(nombre: string): Promise<CuentaConHash[]>;
  porId(idUsuario: string): Promise<CuentaConHash | null>;
  // owner of an active card tapped on a box since `desde` (database UNIX time), if named `nombre`
  porTarjeta(nombre: string, desde: number): Promise<CuentaConHash | null>;
  ahora(): Promise<number>;
  guardar(idUsuario: string, cambios: { rol?: Rol; hash?: Buffer }): Promise<void>;
};

export const contrasenaValida = (c: unknown): c is string => typeof c === "string" && c.length >= 8 && c.length <= 128;
export const REGLA_CONTRASENA = "La contraseña debe tener entre 8 y 128 caracteres.";

const MINIMO = 16; // long enough that guessing the key is hopeless
const COOKIE = "toolnest_sesion";
const SESION_MS = 12 * 60 * 60 * 1000;
const RETO_MS = 90 * 1000; // time to walk to the box and tap
const FALLOS_MAXIMOS = 5;
const BLOQUEO_MS = 15 * 60 * 1000;

// The user id is a per-user salt; 32 bytes fit the existing BINARY(32) column.
export function hashContrasena(idUsuario: string, contrasena: string) {
  return new Promise<Buffer>((ok, mal) =>
    scrypt(contrasena, `toolnest:${idUsuario}`, 32, (e, h) => (e ? mal(e) : ok(h))),
  );
}

// hashes have equal length, so the comparison time doesn't leak the secret
const sha = (s: string) => createHash("sha256").update(s).digest();
const igual = (a: string, b: string) => timingSafeEqual(sha(a), sha(b));

// `tipo` is signed too, so a card challenge can never be used as a session.
const mac = (clave: string, tipo: string, cuerpo: string) => createHmac("sha256", clave).update(`${tipo}.${cuerpo}`).digest("base64url");

function firmar(clave: string, tipo: string, datos: object, duracion: number) {
  const cuerpo = Buffer.from(JSON.stringify({ ...datos, vence: Date.now() + duracion })).toString("base64url");
  return `${cuerpo}.${mac(clave, tipo, cuerpo)}`;
}

function abrir<T>(clave: string, tipo: string, token: unknown): T | null {
  const [cuerpo, firma] = typeof token === "string" ? token.split(".") : [];
  if (!cuerpo || !firma || !igual(firma, mac(clave, tipo, cuerpo))) return null;
  const datos = JSON.parse(Buffer.from(cuerpo, "base64url").toString());
  return datos.vence > Date.now() ? (datos as T) : null;
}

// Fail closed: without a configured key nobody gets in.
function claveConfigurada(res: Response) {
  const clave = process.env.ADMIN_API_KEY ?? "";
  if (clave.length >= MINIMO) return clave;
  res.status(503).json({ error: `Define ADMIN_API_KEY (mínimo ${MINIMO} caracteres) en backend/.env` });
  return null;
}

// What the cookie holds. `huella` changes with the password, so changing it ends other sessions.
type Token = { idUsuario: string; huella: string; tarjeta: boolean };
// What a request knows after looking the user up. idUsuario null: the admin key, not a person.
type Sesion = { idUsuario: string | null; rol: Rol; cuenta: Cuenta; tarjeta: boolean };

const huella = (hash: Buffer) => sha(hash.toString("hex")).toString("hex").slice(0, 16);
const publica = ({ idUsuario, nombre, rol, foto }: Cuenta): Cuenta => ({ idUsuario, nombre, rol, foto });

function abrirSesion(req: Request, res: Response, clave: string, cuenta: CuentaConHash, tarjeta: boolean) {
  const token: Token = { idUsuario: cuenta.idUsuario, huella: huella(cuenta.hash), tarjeta };
  res.cookie(COOKIE, firmar(clave, "sesion", token, SESION_MS), {
    httpOnly: true, // page scripts can't read it
    sameSite: "strict", // other sites can't use it
    secure: req.get("x-forwarded-proto") === "https",
    maxAge: SESION_MS,
  });
  res.sendStatus(204);
}

export function rutas(cuentas: Cuentas) {
  // shortcut: failed attempts are kept in memory, so anyone can lock an account for 15 min; move to the DB with several backends
  const fallos = new Map<string, { n: number; hasta: number }>();

  // The account whose password matches, null if none, "bloqueado" after too many failures.
  async function comprobar(candidatos: CuentaConHash[], contrasena: string) {
    // keyed by account, not by typed name: the database also matches other spellings (andres = Andrés)
    const llave = candidatos.map((c) => c.idUsuario).sort().join();
    if (!llave) return null;
    const previo = fallos.get(llave);
    const vigente = previo && previo.hasta > Date.now() ? previo : { n: 0, hasta: Date.now() + BLOQUEO_MS };
    if (vigente.n >= FALLOS_MAXIMOS) return "bloqueado";
    // counted before the slow hash, so parallel guesses can't slip past the limit
    fallos.set(llave, { ...vigente, n: vigente.n + 1 });
    for (const c of candidatos) {
      if (timingSafeEqual(await hashContrasena(c.idUsuario, contrasena), c.hash)) {
        fallos.delete(llave);
        return c;
      }
    }
    return null;
  }
  const bloqueado = (res: Response) => void res.status(429).json({ error: "Demasiados intentos. Espera 15 minutos." });

  const intentar = (fn: (req: Request, res: Response, clave: string) => Promise<void>): RequestHandler => async (req, res) => {
    const clave = claveConfigurada(res);
    if (!clave) return;
    try {
      await fn(req, res, clave);
    } catch (e) {
      console.error("ToolNest sesión:", e);
      res.status(502).json({ error: "ToolNest database error" });
    }
  };

  // A page load makes many requests at once: they share one lookup. Nothing is kept afterwards,
  // so a removed or demoted user is seen on the very next request.
  const enCurso = new Map<string, Promise<CuentaConHash | null>>();
  function buscar(idUsuario: string) {
    let consulta = enCurso.get(idUsuario);
    if (!consulta) {
      consulta = cuentas.porId(idUsuario).finally(() => enCurso.delete(idUsuario));
      enCurso.set(idUsuario, consulta);
    }
    return consulta;
  }

  // Looks up who is asking, and their current role, before any data is served.
  const requiereSesion: RequestHandler = async (req, res, next) => {
    let sesion: Sesion | null = null;
    await intentar(async (_req, _res, clave) => {
      const enviada = req.get("x-admin-key");
      if (enviada !== undefined && igual(enviada, clave)) {
        const cuenta: Cuenta = { idUsuario: "", nombre: "Clave de administrador", rol: "admin", foto: null };
        sesion = { idUsuario: null, rol: "admin", cuenta, tarjeta: false };
      } else {
        const cookie = new RegExp(`(?:^|;\\s*)${COOKIE}=([\\w.-]+)`).exec(req.get("cookie") ?? "")?.[1];
        const token = abrir<Token>(clave, "sesion", cookie);
        const cuenta = token && (await buscar(token.idUsuario));
        if (!token || !cuenta || !igual(token.huella, huella(cuenta.hash))) {
          return void res.status(401).json({ error: "Inicia sesión." });
        }
        // a card alone never gives admin rights
        const rol = token.tarjeta ? "usuario" : cuenta.rol;
        sesion = { idUsuario: cuenta.idUsuario, rol, cuenta: { ...publica(cuenta), rol }, tarjeta: token.tarjeta };
      }
    })(req, res, next);
    if (!sesion) return;
    res.locals.sesion = sesion;
    next();
  };

  const conContrasena = intentar(async (req, res, clave) => {
    const { nombre, contrasena } = req.body ?? {};
    const malas = () => void res.status(401).json({ error: "Nombre o contraseña incorrectos." });
    if (typeof nombre !== "string" || typeof contrasena !== "string" || contrasena.length > 128) return malas();
    const cuenta = await comprobar(await cuentas.porNombre(nombre.trim()), contrasena);
    if (cuenta === "bloqueado") return bloqueado(res);
    if (!cuenta) return malas();
    abrirSesion(req, res, clave, cuenta, false);
  });

  const pedirTarjeta = intentar(async (req, res, clave) => {
    const nombre = typeof req.body?.nombre === "string" ? req.body.nombre.trim() : "";
    if (!nombre) return void res.status(400).json({ error: "Escribe tu nombre." });
    res.json({ reto: firmar(clave, "tarjeta", { nombre, desde: await cuentas.ahora() }, RETO_MS) });
  });

  // Anyone could be waiting for the next tap, so the card must belong to the typed name.
  const conTarjeta = intentar(async (req, res, clave) => {
    const reto = abrir<{ nombre: string; desde: number }>(clave, "tarjeta", req.body?.reto);
    if (!reto) return void res.status(401).json({ error: "Se acabó el tiempo. Intenta de nuevo." });
    const cuenta = await cuentas.porTarjeta(reto.nombre, reto.desde);
    if (!cuenta) return void res.sendStatus(202); // keep waiting
    abrirSesion(req, res, clave, cuenta, true);
  });

  const salir: RequestHandler = (_req, res) => void res.clearCookie(COOKIE).sendStatus(204);

  const quienSoy: RequestHandler = (_req, res) => {
    const { idUsuario, cuenta } = res.locals.sesion as Sesion;
    res.json({ ...cuenta, idUsuario });
  };

  const soloAdmin: RequestHandler = (_req, res, next) => {
    if ((res.locals.sesion as Sesion).rol !== "admin") {
      return void res.status(403).json({ error: "Solo un admin puede hacer esto. Entra con tu contraseña." });
    }
    next();
  };

  // Own password: the current one is required even with a session (an open browser, a card tap).
  const cambiarContrasena = intentar(async (req, res, clave) => {
    const { idUsuario, tarjeta } = res.locals.sesion as Sesion;
    const { actual, nueva } = req.body ?? {};
    if (!contrasenaValida(nueva)) return void res.status(400).json({ error: REGLA_CONTRASENA });
    const yo = idUsuario ? await cuentas.porId(idUsuario) : null;
    const correcta = yo && typeof actual === "string" && actual.length <= 128 ? await comprobar([yo], actual) : null;
    if (correcta === "bloqueado") return bloqueado(res);
    // 400, not 401: the session is fine, so the page must not jump to the login screen
    if (!correcta) return void res.status(400).json({ error: "La contraseña actual no es correcta." });
    const hash = await hashContrasena(correcta.idUsuario, nueva);
    await cuentas.guardar(correcta.idUsuario, { hash });
    abrirSesion(req, res, clave, { ...correcta, hash }, tarjeta); // this browser stays signed in
  });

  // Admins set someone's role and, optionally, a new password for them.
  const cambiarAcceso = intentar(async (req, res) => {
    const yo = (res.locals.sesion as Sesion).idUsuario;
    const id = req.params.id;
    const { rol, contrasena } = req.body ?? {};
    const nueva: unknown = contrasena === "" ? undefined : contrasena;
    if (!ROLES.includes(rol)) return void res.status(400).json({ error: "Selecciona un rol." });
    if (nueva !== undefined && !contrasenaValida(nueva)) return void res.status(400).json({ error: REGLA_CONTRASENA });
    const cuenta = await cuentas.porId(id);
    if (!cuenta) return void res.status(404).json({ error: "Ese usuario no existe." });
    // so there is always an admin left, and own passwords always need the current one
    if (cuenta.idUsuario === yo && (rol !== "admin" || nueva !== undefined)) {
      return void res.status(400).json({ error: "No puedes quitarte el rol admin; tu contraseña se cambia en tu menú." });
    }
    const hash = nueva === undefined ? undefined : await hashContrasena(cuenta.idUsuario, nueva);
    await cuentas.guardar(cuenta.idUsuario, { rol, hash });
    res.sendStatus(204);
  });

  return { conContrasena, pedirTarjeta, conTarjeta, salir, requiereSesion, quienSoy, soloAdmin, cambiarContrasena, cambiarAcceso };
}
