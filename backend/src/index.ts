import express from "express";
import dotenv from "dotenv";
import prisma from "./lib/prisma.js";
import { rutas } from "./lib/auth.js";
import { guardarReadme, leerFoto, leerReadme, SinBucket, TIPOS, type Extension } from "./lib/fotos.js";
import { cambiarEstatus, cambiarFoto, crearEtiqueta, crearUsuario, cuentas, leerPulso, leerTabla } from "./lib/toolnest.js";
import { leerImagen, REGLA_FOTO, validarUsuario } from "./lib/usuario.js";

dotenv.config();

const app = express();
const port = Number(process.env.PORT) || 3001;
const sesion = rutas(cuentas);

// No CORS: the frontend reaches the backend through its own /api proxy (same origin).
app.get("/health", (_req, res) => {
  res.json({ status: "ok" });
});

app.post("/login", express.json(), sesion.conContrasena);
app.post("/logout", sesion.salir);

// Everything below, reading included, needs a session. Writing also needs the admin role,
// checked before the larger body (a photo) is parsed.
app.use(sesion.requiereSesion);
app.get("/sesion", sesion.quienSoy);
app.put("/mi-contrasena", express.json(), sesion.cambiarContrasena);
app.put("/usuarios/:id/acceso", sesion.soloAdmin, express.json(), sesion.cambiarAcceso);
app.put("/usuarios/:id/estatus", sesion.soloAdmin, express.json(), async (req, res) => {
  const { activo } = req.body ?? {};
  if (typeof activo !== "boolean") return void res.status(400).json({ error: "Indica si la cuenta queda activa." });
  // so there is always an admin left
  if (req.params.id === res.locals.sesion.idUsuario) return void res.status(400).json({ error: "No puedes desactivar tu propia cuenta." });
  try {
    if (!(await cambiarEstatus(req.params.id, activo))) return void res.status(404).json({ error: "Ese usuario no existe." });
    res.sendStatus(204);
  } catch (e) {
    console.error("ToolNest estatus:", e);
    res.status(502).json({ error: "ToolNest database error" });
  }
});
app.post("/usuarios", sesion.soloAdmin, express.json({ limit: "1mb" }));
// Anyone signed in can change their own picture, banner and README.
const sinPerfil = (res: express.Response) => void res.status(400).json({ error: "La clave de administrador no tiene perfil." });
const subirImagen = (columna: "fotoDePerfil" | "portada"): express.RequestHandler => async (req, res) => {
  const idUsuario: string | null = res.locals.sesion.idUsuario;
  const foto = leerImagen(req.body?.foto);
  if (!idUsuario) return sinPerfil(res);
  if (!foto) return void res.status(400).json({ error: REGLA_FOTO });
  try {
    await cambiarFoto(idUsuario, foto, columna);
    res.sendStatus(204);
  } catch (e) {
    console.error(`ToolNest ${columna}:`, e);
    if (e instanceof SinBucket) return void res.status(503).json({ error: e.message });
    res.status(502).json({ error: "ToolNest database error" });
  }
};
app.put("/mi-foto", express.json({ limit: "1mb" }), subirImagen("fotoDePerfil"));
app.put("/mi-portada", express.json({ limit: "1mb" }), subirImagen("portada"));
const MAXIMO_README = 64 * 1024; // bytes of markdown
app.put("/mi-readme", express.json({ limit: "256kb" }), async (req, res) => {
  const idUsuario: string | null = res.locals.sesion.idUsuario;
  const { readme } = req.body ?? {};
  if (!idUsuario) return sinPerfil(res);
  if (typeof readme !== "string" || Buffer.byteLength(readme) > MAXIMO_README) {
    return void res.status(400).json({ error: "El README debe ser texto de máximo 64 KB." });
  }
  try {
    await guardarReadme(idUsuario, readme.trim() ? readme : "");
    res.sendStatus(204);
  } catch (e) {
    console.error("ToolNest README:", e);
    if (e instanceof SinBucket) return void res.status(503).json({ error: e.message });
    res.status(502).json({ error: "ToolNest bucket error" });
  }
});
// Anyone signed in can read anyone's README, like the rest of the data.
app.get("/usuarios/:id/readme", async (req, res) => {
  if (!/^[0-9a-f-]{36}$/.test(req.params.id)) return void res.sendStatus(404);
  try {
    const texto = await leerReadme(req.params.id);
    if (texto === null) return void res.sendStatus(404);
    // plain text, so a browser never renders it as a page
    res.set({ "Cache-Control": "private, no-cache", "X-Content-Type-Options": "nosniff" }).type("text/plain; charset=utf-8").send(texto);
  } catch (e) {
    console.error("ToolNest README:", e);
    if (e instanceof SinBucket) return void res.status(503).json({ error: e.message });
    res.status(502).json({ error: "ToolNest bucket error" });
  }
});
app.use(express.json());

app.get("/users", async (_req, res) => {
  const users = await prisma.user.findMany();
  res.json(users);
});

app.post("/users", sesion.soloAdmin, async (req, res) => {
  const { email, name } = req.body;
  const user = await prisma.user.create({ data: { email, name } });
  res.status(201).json(user);
});

app.get("/fotos/:archivo", async (req, res) => {
  const m = /^[0-9a-f-]{36}\.(jpg|png|webp)$/.exec(req.params.archivo);
  if (!m) return void res.sendStatus(404);
  try {
    const bytes = await leerFoto(m[0]);
    if (!bytes) return void res.sendStatus(404);
    res
      .set({ "Cache-Control": "private, no-cache", "X-Content-Type-Options": "nosniff" })
      .type(TIPOS[m[1] as Extension])
      .send(bytes);
  } catch (e) {
    console.error("ToolNest foto:", e);
    res.sendStatus(502);
  }
});

app.post("/usuarios", async (req, res) => {
  const u = validarUsuario(req.body);
  if (u.error !== undefined) return void res.status(400).json({ error: u.error });
  try {
    const creado = await crearUsuario(u);
    if (creado === "sin-equipo") return void res.status(400).json({ error: "Ese equipo no existe." });
    if (creado === "tarjeta-ocupada") return void res.status(409).json({ error: "Esa tarjeta ya está registrada." });
    res.status(201).json(creado);
  } catch (e) {
    console.error("ToolNest crear usuario:", e);
    if (e instanceof SinBucket) return void res.status(503).json({ error: e.message });
    res.status(502).json({ error: "ToolNest database error" });
  }
});

app.post("/etiquetas-herramienta", sesion.soloAdmin, async (req, res) => {
  const epc = typeof req.body?.epc === "string" ? req.body.epc.trim() : ""; // as the master stored it, so the joins match
  const nombre = typeof req.body?.nombre === "string" ? req.body.nombre.trim() : "";
  if (!/^[0-9A-F]{1,64}$/i.test(epc)) return void res.status(400).json({ error: "EPC inválido." });
  if (!nombre || nombre.length > 255) return void res.status(400).json({ error: "Escribe el nombre común (máximo 255 caracteres)." });
  try {
    const creada = await crearEtiqueta(epc, nombre);
    if (creada === "ocupada") return void res.status(409).json({ error: "Esa etiqueta ya está registrada." });
    res.status(201).json(creada);
  } catch (e) {
    console.error("ToolNest crear etiqueta:", e);
    res.status(502).json({ error: "ToolNest database error" });
  }
});

app.get("/pulso", async (_req, res) => {
  try {
    res.json(await leerPulso());
  } catch (e) {
    console.error("ToolNest pulso:", e);
    res.status(502).json({ error: "ToolNest database error" });
  }
});

// One GET per ToolNest table, as frontend/src/lib/api.ts expects (/api/<endpoint> is proxied here).
app.get("/:endpoint", async (req, res, next) => {
  try {
    const rows = await leerTabla(req.params.endpoint, Number(req.query.limit) || undefined);
    if (!rows) return next(); // not a ToolNest endpoint
    res.json(rows);
  } catch (e) {
    console.error(`ToolNest ${req.params.endpoint}:`, e);
    res.status(502).json({ error: "ToolNest database error" });
  }
});

// Only this computer by default; set HOST=0.0.0.0 when the frontend runs on another machine.
const host = process.env.HOST || "127.0.0.1";
app.listen(port, host, () => {
  console.log(`Backend listening on http://${host}:${port}`);
});