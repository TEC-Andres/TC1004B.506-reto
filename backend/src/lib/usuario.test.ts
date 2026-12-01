import { test } from "node:test";
import assert from "node:assert/strict";
import type { Request, RequestHandler, Response } from "express";
import { hashContrasena, rutas, type CuentaConHash, type Rol } from "./auth.js";
import { validarUsuario } from "./usuario.js";

const url = (tipo: string, bytes: number[] | Buffer) => `data:image/${tipo};base64,${Buffer.from(bytes).toString("base64")}`;
const foto = url("jpeg", [0xff, 0xd8, 0xff, 0xe0]);
const ok = { nombre: " Ana ", tarjetaID: "a1b2c3d4", equipoID: "81c70dbc-0000-11f1-89ec-000000000000", rol: "usuario", foto };

test("validarUsuario", () => {
  const r = validarUsuario(ok);
  assert.equal(r.nombre, "Ana");
  assert.equal(r.tarjetaID, "A1B2C3D4");
  assert.equal(r.foto?.ext, "jpg");
  assert.equal(r.contrasena, undefined);
  assert.equal(validarUsuario({ ...ok, rol: "admin", contrasena: "12345678" }).contrasena, "12345678");
  assert.equal(validarUsuario({ ...ok, foto: url("png", [0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]) }).foto?.ext, "png");
  assert.equal(validarUsuario({ ...ok, foto: url("webp", Buffer.from("RIFF0000WEBP")) }).foto?.ext, "webp");
  for (const malo of [
    undefined,
    { ...ok, nombre: "  " },
    { ...ok, nombre: "x".repeat(31) },
    { ...ok, tarjetaID: "../etc" },
    { ...ok, tarjetaID: "A1B2C3" },
    { ...ok, equipoID: undefined },
    { ...ok, equipoID: "1" },
    { ...ok, rol: "root" },
    { ...ok, rol: "admin" }, // an admin needs a password
    { ...ok, contrasena: "corta" },
    { ...ok, foto: url("jpeg", Buffer.from("hola")) },
    { ...ok, foto: url("gif", Buffer.from("GIF89a")) },
    { ...ok, foto: url("jpeg", Buffer.concat([Buffer.from([0xff, 0xd8, 0xff]), Buffer.alloc(800_000)])) },
    { ...ok, foto: undefined },
  ]) assert.ok(validarUsuario(malo).error);
});

// A fake database, and a way to run one handler and record what it answered.
async function montar() {
  const base = new Map<string, CuentaConHash>();
  for (const [id, nombre, rol] of [["id-ana", "Ana", "admin"], ["id-beto", "Beto", "usuario"]] as [string, string, Rol][]) {
    base.set(id, { idUsuario: id, nombre, rol, foto: null, hash: await hashContrasena(id, "secreta123") });
  }
  const estado = { toque: null as string | null, consultas: 0 };
  const copia = (id: string | null) => (id && base.has(id) ? { ...base.get(id)! } : null);
  const r = rutas({
    porNombre: async (n) => [...base.values()].filter((c) => c.nombre === n),
    porId: async (id) => (estado.consultas++, copia(id)),
    porTarjeta: async () => copia(estado.toque),
    ahora: async () => 1000,
    guardar: async (id, { rol, hash }) => {
      const c = base.get(id)!;
      base.set(id, { ...c, rol: rol ?? c.rol, hash: hash ?? c.hash });
    },
  });

  async function llamar(handler: RequestHandler, { body = {}, cabeceras = {}, locals = {}, params = {} }: {
    body?: unknown; cabeceras?: Record<string, string>; locals?: object; params?: object;
  } = {}) {
    const x = { estado: 200, cookie: "", json: null as any, siguio: false, locals: { ...locals } as any };
    const res = {
      locals: x.locals,
      status(c: number) { x.estado = c; return res; },
      sendStatus(c: number) { x.estado = c; return res; },
      json(j: unknown) { x.json = j; return res; },
      cookie(n: string, v: string) { x.cookie = `${n}=${v}`; return res; },
    } as unknown as Response;
    const req = { body, params, get: (n: string) => cabeceras[n] } as unknown as Request;
    await handler(req, res, () => { x.siguio = true; });
    return x;
  }

  const entrar = async (nombre: string, contrasena = "secreta123") =>
    llamar(r.conContrasena, { body: { nombre, contrasena } });
  const con = (cookie: string) => llamar(r.requiereSesion, { cabeceras: { cookie } });
  return { base, estado, r, llamar, entrar, con };
}

const clave = "k".repeat(32);

test("sesión y roles", async () => {
  const { base, estado, r, llamar, entrar, con } = await montar();

  delete process.env.ADMIN_API_KEY;
  assert.equal((await llamar(r.requiereSesion, { cabeceras: { "x-admin-key": "" } })).estado, 503);
  assert.equal((await entrar("Ana")).estado, 503);
  process.env.ADMIN_API_KEY = clave;

  // password
  assert.equal((await entrar("Ana", "mala")).estado, 401);
  assert.equal((await entrar("Nadie")).estado, 401);
  const login = await entrar("Ana");
  assert.equal(login.estado, 204);
  const sesion = await con(`a=1; ${login.cookie}`);
  assert.ok(sesion.siguio);
  assert.deepEqual([sesion.locals.sesion.idUsuario, sesion.locals.sesion.rol], ["id-ana", "admin"]);
  const yo = (await llamar(r.quienSoy, { locals: sesion.locals })).json;
  assert.ok(yo.nombre === "Ana" && !("hash" in yo));

  // forged or missing sessions
  assert.equal((await llamar(r.requiereSesion)).estado, 401);
  assert.equal((await con(login.cookie + "x")).estado, 401);
  assert.equal((await llamar(r.requiereSesion, { cabeceras: { "x-admin-key": "otra" } })).estado, 401);
  assert.ok((await llamar(r.requiereSesion, { cabeceras: { "x-admin-key": clave } })).siguio);

  // simultaneous requests share one lookup, later ones ask again
  estado.consultas = 0;
  await Promise.all([con(login.cookie), con(login.cookie), con(login.cookie)]);
  await con(login.cookie);
  assert.equal(estado.consultas, 2);

  // the role is read on every request: demotion and removal apply at once
  assert.ok((await llamar(r.soloAdmin, { locals: sesion.locals })).siguio);
  base.set("id-ana", { ...base.get("id-ana")!, rol: "usuario" });
  const degradada = await con(login.cookie);
  assert.equal(degradada.locals.sesion.rol, "usuario");
  assert.equal((await llamar(r.soloAdmin, { locals: degradada.locals })).estado, 403);
  base.delete("id-ana");
  const borrada = await con(login.cookie);
  assert.deepEqual([borrada.estado, borrada.siguio], [401, false]);

  // card: waits for the tap, never admin, and the challenge is not a session
  base.set("id-ana", { idUsuario: "id-ana", nombre: "Ana", rol: "admin", foto: null, hash: await hashContrasena("id-ana", "secreta123") });
  const { reto } = (await llamar(r.pedirTarjeta, { body: { nombre: "Ana" } })).json;
  assert.equal((await llamar(r.conTarjeta, { body: { reto } })).estado, 202);
  assert.equal((await llamar(r.conTarjeta, { body: { reto: "falso.reto" } })).estado, 401);
  assert.equal((await con(`toolnest_sesion=${reto}`)).estado, 401);
  estado.toque = "id-ana";
  const tarjeta = await llamar(r.conTarjeta, { body: { reto } });
  assert.equal((await con(tarjeta.cookie)).locals.sesion.rol, "usuario");

  // lockout after repeated failures, even with the right password afterwards
  for (let i = 0; i < 5; i++) await entrar("Ana", "mala");
  assert.equal((await entrar("Ana")).estado, 429);
});

test("cambios de contraseña y rol", async () => {
  process.env.ADMIN_API_KEY = clave;
  const { base, r, llamar, entrar, con } = await montar();
  const beto = (await entrar("Beto")).cookie;
  const otraDeBeto = (await entrar("Beto")).cookie;
  const como = async (cookie: string) => (await con(cookie)).locals;

  // own password: needs the current one, stored hashed, ends the other sessions only
  const cambiar = async (actual: string, nueva: string) =>
    llamar(r.cambiarContrasena, { body: { actual, nueva }, locals: await como(beto) });
  assert.equal((await cambiar("mala", "nueva-clave-1")).estado, 400);
  assert.equal((await cambiar("secreta123", "corta")).estado, 400);
  const cambio = await cambiar("secreta123", "nueva-clave-1");
  assert.equal(cambio.estado, 204);
  assert.deepEqual(base.get("id-beto")!.hash, await hashContrasena("id-beto", "nueva-clave-1"));
  assert.ok((await con(cambio.cookie)).siguio);
  await new Promise((ok) => setImmediate(ok));
  assert.equal((await con(otraDeBeto)).estado, 401);
  assert.equal((await entrar("Beto")).estado, 401);
  assert.equal((await entrar("Beto", "nueva-clave-1")).estado, 204);

  // roles
  const ana = await como((await entrar("Ana")).cookie);
  const acceso = (id: string, body: object) => llamar(r.cambiarAcceso, { params: { id }, body, locals: ana });
  assert.equal((await acceso("id-beto", { rol: "root" })).estado, 400);
  assert.equal((await acceso("id-nadie", { rol: "admin" })).estado, 404);
  assert.equal((await acceso("id-ana", { rol: "usuario" })).estado, 400);
  assert.equal((await acceso("id-ana", { rol: "admin", contrasena: "sin-la-actual" })).estado, 400);
  const antes = base.get("id-beto")!.hash;
  assert.equal((await acceso("id-beto", { rol: "admin", contrasena: "" })).estado, 204);
  assert.deepEqual([base.get("id-beto")!.rol, base.get("id-beto")!.hash], ["admin", antes]);
  assert.equal((await acceso("id-beto", { rol: "usuario", contrasena: "puesta-por-ana" })).estado, 204);
  assert.equal((await entrar("Beto", "puesta-por-ana")).estado, 204);
});
