import type { Acceso, ConsultaIA, Data, Rol, Sesion, Usuario } from "./types";
import { demoData } from "./mock";

// Each table is one GET endpoint. /api/* is proxied to BACKEND_URL (next.config.ts),
// which reads the Aiven MySQL database. Keep this map in sync with the backend.
export const ENDPOINTS: Record<keyof Data, string> = {
  objetos: "objetos",
  usuarios: "usuarios",
  equipos: "equipos",
  cajas: "cajas",
  rfid: "rfid",
  controladores: "controladores",
  sensores: "sensores",
  actuadores: "actuadores",
  etiquetas: "etiquetas-herramienta",
  permisos: "permisos-acceso",
  lecturas: "lecturas-sensores",
  eventosInventario: "eventos-inventario",
  accesos: "accesos",
  eventosActuadores: "eventos-actuadores",
  historial: "historial",
  consultasIA: "consultas-ia",
};

// The backend wants a login: show the form instead of falling back to demo data.
export class SinSesion extends Error {}

async function getJSON<T>(path: string): Promise<T> {
  const res = await fetch(`/api/${path}`, { cache: "no-store" });
  if (res.status === 401) throw new SinSesion();
  if (!res.ok) throw new Error(`${path}: HTTP ${res.status}`);
  return res.json();
}

export type Source = "live" | "demo";

// All-or-nothing: mixing live rows with demo rows would show joins that don't exist.
export async function loadAll(): Promise<{ data: Data; source: Source; error?: string }> {
  const keys = Object.keys(ENDPOINTS) as (keyof Data)[];
  try {
    const rows = await Promise.all(keys.map((k) => getJSON<unknown[]>(ENDPOINTS[k])));
    const data = Object.fromEntries(keys.map((k, i) => [k, rows[i]])) as Data;
    return { data, source: "live" };
  } catch (e) {
    if (e instanceof SinSesion) throw e;
    return { data: demoData(), source: "demo", error: e instanceof Error ? e.message : String(e) };
  }
}

export async function askAI(pregunta: string): Promise<ConsultaIA> {
  const res = await fetch(`/api/${ENDPOINTS.consultasIA}`, {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({ pregunta }),
  });
  if (!res.ok) throw new Error(`HTTP ${res.status}`);
  return res.json();
}

export const accesosRecientes = () => getJSON<Acceso[]>(`${ENDPOINTS.accesos}?limit=20`);

export async function crearUsuario(nuevo: { nombre: string; tarjetaID: string; equipoID: string; rol: Rol; contrasena: string; foto: string }): Promise<Pick<Usuario, "idUsuario">> {
  const res = await enviar(ENDPOINTS.usuarios, nuevo);
  const cuerpo = await res.json().catch(() => null);
  if (!res.ok) throw new Error(cuerpo?.error ?? `HTTP ${res.status}`);
  return cuerpo;
}

export async function crearEtiqueta(epc: string, nombre: string) {
  await exigir(await enviar(ENDPOINTS.etiquetas, { epc, nombre }));
}

// null when the backend can't say who we are (demo mode); a missing session throws SinSesion.
export async function leerSesion(): Promise<Sesion | null> {
  try {
    return await getJSON<Sesion>("sesion");
  } catch (e) {
    if (e instanceof SinSesion) throw e;
    return null;
  }
}

function enviar(ruta: string, cuerpo: object = {}, method = "POST") {
  return fetch(`/api/${ruta}`, {
    method,
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify(cuerpo),
  });
}

async function exigir(res: Response) {
  if (!res.ok) throw new Error((await res.json().catch(() => null))?.error ?? `HTTP ${res.status}`);
  return res;
}

export async function entrarConContrasena(nombre: string, contrasena: string) {
  await exigir(await enviar("login", { nombre, contrasena }));
}

export async function cerrarSesion() {
  await exigir(await enviar("logout"));
}

export async function cambiarContrasena(actual: string, nueva: string) {
  await exigir(await enviar("mi-contrasena", { actual, nueva }, "PUT"));
}

export async function cambiarAcceso(idUsuario: Usuario["idUsuario"], rol: Rol, contrasena: string) {
  await exigir(await enviar(`${ENDPOINTS.usuarios}/${idUsuario}/acceso`, { rol, contrasena }, "PUT"));
}

export async function cambiarEstatus(idUsuario: Usuario["idUsuario"], activo: boolean) {
  await exigir(await enviar(`${ENDPOINTS.usuarios}/${idUsuario}/estatus`, { activo }, "PUT"));
}

export async function cambiarFoto(foto: string, ruta: "mi-foto" | "mi-portada" = "mi-foto") {
  await exigir(await enviar(ruta, { foto }, "PUT"));
}

export async function guardarReadme(readme: string) {
  await exigir(await enviar("mi-readme", { readme }, "PUT"));
}

// The user's README as markdown, or null if they haven't written one.
export async function leerReadme(idUsuario: Usuario["idUsuario"]) {
  const res = await fetch(`/api/${ENDPOINTS.usuarios}/${idUsuario}/readme`);
  if (res.status === 404) return null;
  return (await exigir(res)).text();
}

// Newest device write per log table, and which boxes are on (backend /pulso).
export function leerPulso() {
  return getJSON<{ ultimo: string; enLinea: Record<string, boolean> }>("pulso");
}
