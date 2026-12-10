// Pure functions that turn raw table rows into what the screens show.
// No React here, so this file can be tested with `node --test`.
import type {
  Acceso, Caja, Controlador, Data, EtiquetaHerramienta, EventoInventario, Objeto, Usuario,
} from "./types";

const t = (iso: string) => Date.parse(iso);
const newestFirst = <T,>(get: (x: T) => string) => (a: T, b: T) => t(get(b)) - t(get(a));

export function indexes(d: Data) {
  const map = <T, K>(rows: T[], key: (r: T) => K) => new Map(rows.map((r) => [key(r), r]));
  const controlador = map(d.controladores, (c) => c.controladorID);
  const sensor = map(d.sensores, (s) => s.sensorID);
  const actuador = map(d.actuadores, (a) => a.actuadorID);
  const rfid = map(d.rfid, (r) => r.tarjetaID);
  const usuario = map(d.usuarios, (u) => u.idUsuario);
  return {
    objeto: map(d.objetos, (o) => o.objetoID),
    usuario,
    equipo: map(d.equipos, (e) => e.equipoID),
    caja: map(d.cajas, (c) => c.cajaID),
    etiqueta: map(d.etiquetas, (e) => e.epc),
    controlador,
    sensor,
    actuador,
    cajaDeSensor: (id: number) => controlador.get(sensor.get(id)?.controladorID ?? -1)?.cajaID ?? null,
    cajaDeActuador: (id: number) => controlador.get(actuador.get(id)?.controladorID ?? -1)?.cajaID ?? null,
    // Accesos -> RFID -> Usuario (the access row does not store the user twice).
    usuarioDeTarjeta: (tarjetaID: string | null): Usuario | null =>
      tarjetaID ? usuario.get(rfid.get(tarjetaID)?.idUsuario ?? -1) ?? null : null,
  };
}
export type Ix = ReturnType<typeof indexes>;

// A tool is attributed to the last authorized opening of that box shortly before it left.
const CUSTODIO_VENTANA_MS = 15 * 60_000;

export type EstadoHerramienta = {
  etiqueta: EtiquetaHerramienta;
  objeto: Objeto | null;
  ultimo: EventoInventario | null;
  cajaID: number | null; // box where it was last read
  dentro: boolean | null; // null = never read by any box
  custodio: { usuario: Usuario | null; acceso: Acceso } | null;
};

export function inventario(d: Data, ix: Ix): EstadoHerramienta[] {
  const ultimoPorEpc = new Map<string, EventoInventario>();
  for (const ev of d.eventosInventario) {
    const prev = ultimoPorEpc.get(ev.epcLeido);
    if (!prev || t(ev.fechaYHora) > t(prev.fechaYHora)) ultimoPorEpc.set(ev.epcLeido, ev);
  }
  // Tags the boxes read but nobody registered yet: listed too (no object), so they can be named.
  const sinRegistrar = [...ultimoPorEpc.keys()]
    .filter((epc) => !ix.etiqueta.has(epc))
    .map((epc): EtiquetaHerramienta => ({ epc, objetoID: -1, fechaDeRegistro: ultimoPorEpc.get(epc)!.fechaYHora, estatus: false }));
  return [...d.etiquetas, ...sinRegistrar].map((etiqueta) => {
    const ultimo = ultimoPorEpc.get(etiqueta.epc) ?? null;
    const cajaID = ultimo ? ix.cajaDeSensor(ultimo.sensorID) : null;
    const dentro = ultimo ? ultimo.tipoEvento !== "salida" : null;
    let custodio: EstadoHerramienta["custodio"] = null;
    if (ultimo && !dentro) {
      const salida = t(ultimo.fechaYHora);
      const acceso = d.accesos
        .filter((a) => a.cajaID === cajaID && a.resultado === "autorizado")
        .filter((a) => t(a.fechaYHora) <= salida && salida - t(a.fechaYHora) <= CUSTODIO_VENTANA_MS)
        .sort(newestFirst((a) => a.fechaYHora))[0];
      if (acceso) custodio = { acceso, usuario: ix.usuarioDeTarjeta(acceso.tarjetaID) };
    }
    return { etiqueta, objeto: ix.objeto.get(etiqueta.objetoID) ?? null, ultimo, cajaID, dentro, custodio };
  });
}

export function eventosDeEpc(d: Data, epc: string) {
  return d.eventosInventario.filter((e) => e.epcLeido === epc).sort(newestFirst((e) => e.fechaYHora));
}

export function lecturasDe(d: Data, sensorID: number) {
  return d.lecturas
    .filter((l) => l.sensorID === sensorID)
    .sort((a, b) => t(a.fechaYHora) - t(b.fechaYHora));
}

export function controladorDe(d: Data, cajaID: number): Controlador | null {
  return d.controladores.find((c) => c.cajaID === cajaID) ?? null;
}

export function accesosDe(d: Data, filtro: (a: Acceso) => boolean) {
  return d.accesos.filter(filtro).sort(newestFirst((a) => a.fechaYHora));
}

// Who is using an unlocked box: the last card authorized at it (the box locks again when the door closes).
export function usuarioEnUso(d: Data, ix: Ix, caja: Caja): Usuario | null {
  if (caja.estaBloqueada) return null;
  const acceso = accesosDe(d, (a) => a.cajaID === caja.cajaID && a.resultado === "autorizado")[0];
  return acceso ? ix.usuarioDeTarjeta(acceso.tarjetaID) : null;
}

export type Tono = "ok" | "warn" | "bad" | "neutral";
export type TipoActividad = "acceso" | "inventario" | "actuador" | "historial";
export type Actividad = {
  key: string;
  tipo: TipoActividad;
  fecha: string;
  cajaID: number | null;
  titulo: string;
  detalle: string | null;
  tono: Tono;
  epc?: string; // inventario: tag read
  autor?: string; // acceso: user, historial: author
  evento?: string; // inventario: deteccion | entrada | salida
};

// Merges the four log tables into a single newest-first feed.
export function actividad(d: Data, ix: Ix): Actividad[] {
  const items: Actividad[] = [];
  for (const a of d.accesos) {
    const u = ix.usuarioDeTarjeta(a.tarjetaID);
    const ok = a.resultado === "autorizado";
    items.push({
      key: `a${a.accesoID}`, tipo: "acceso", fecha: a.fechaYHora, cajaID: a.cajaID,
      titulo: `${ok ? "Acceso autorizado" : "Acceso denegado"}: ${u?.nombreDeUsuario ?? `tarjeta ${a.codigoLeido}`}`,
      detalle: a.motivo, tono: ok ? "ok" : "bad", autor: u?.nombreDeUsuario,
    });
  }
  for (const e of d.eventosInventario) {
    const nombre = ix.objeto.get(ix.etiqueta.get(e.epcLeido)?.objetoID ?? -1)?.nombreDeObjeto;
    const verbo = { deteccion: "Detectada", entrada: "Entró", salida: "Salió" }[e.tipoEvento];
    items.push({
      key: `i${e.eventoInventarioID}`, tipo: "inventario", fecha: e.fechaYHora, cajaID: ix.cajaDeSensor(e.sensorID),
      titulo: `${verbo}: ${nombre ?? "etiqueta desconocida"}`, detalle: `EPC ${e.epcLeido}`,
      tono: e.tipoEvento === "salida" ? "warn" : nombre ? "neutral" : "bad",
      epc: e.epcLeido, evento: e.tipoEvento,
    });
  }
  for (const e of d.eventosActuadores) {
    const act = ix.actuador.get(e.actuadorID);
    items.push({
      key: `x${e.eventoActuadorID}`, tipo: "actuador", fecha: e.fechaYHora, cajaID: ix.cajaDeActuador(e.actuadorID),
      titulo: `${act?.nombreActuador ?? "Actuador"}: ${e.accion}`, detalle: e.detalle,
      tono: /alarma/i.test(e.accion) ? "bad" : "neutral",
    });
  }
  for (const h of d.historial) {
    items.push({
      key: `h${h.historialID}`, tipo: "historial", fecha: h.fechaYHoraDeCambio, cajaID: h.cajaID,
      titulo: h.registroDeCambio, detalle: `por ${h.autor}`, tono: "neutral", autor: h.autor,
    });
  }
  return items.sort(newestFirst((x) => x.fecha));
}

const CALIFICADORES = /(\w+):("[^"]*"|\S*)/g;
const TIPO_ALIAS: Record<string, TipoActividad> = { access: "acceso", inventory: "inventario", actuator: "actuador", change: "historial" };
const EVENTO_ALIAS: Record<string, string> = { entry: "entrada", exit: "salida", detection: "deteccion" };
const ESTADO_ALIAS: Record<string, boolean | null> = { in: true, out: false, unread: null };

// Search qualifiers per page (English, GitHub-style: `type:access author:"María" free text`).
export const CLAVES_ACTIVIDAD = ["type", "event", "rfid", "author", "team", "box"] as const;
export const CLAVES_HERRAMIENTAS = ["status", "box", "team", "category", "rfid", "holder"] as const;

function parseBusqueda(q: string, claves: readonly string[]) {
  const f: Record<string, string> = {};
  const texto = q.replace(CALIFICADORES, (m, k: string, v: string) => {
    k = k.toLowerCase();
    if (!claves.includes(k)) return m;
    f[k] = v.replace(/^"|"$/g, "").toLowerCase();
    return " ";
  }).trim().toLowerCase();
  return { f, texto };
}

// Values match by prefix/substring so results narrow while the user is still typing.
const prefijo = <T,>(alias: Record<string, T>, v: string) => Object.entries(alias).find(([k]) => k.startsWith(v))?.[1];
const incluye = (campo: string | undefined | null, v: string) => !!campo?.toLowerCase().includes(v);

export function filtrarActividad(items: Actividad[], q: string, ix: Ix) {
  const { f, texto } = parseBusqueda(q, CLAVES_ACTIVIDAD);
  const tipo = f.type ? prefijo(TIPO_ALIAS, f.type) : undefined;
  const evento = f.event ? prefijo(EVENTO_ALIAS, f.event) : undefined;
  return items.filter((a) => {
    const caja = a.cajaID == null ? undefined : ix.caja.get(a.cajaID);
    return (!f.type || a.tipo === tipo) &&
      (!f.event || a.evento === evento) &&
      (!f.rfid || incluye(a.epc, f.rfid)) &&
      (!f.author || incluye(a.autor, f.author)) &&
      (!f.box || incluye(caja?.nombreDeCaja, f.box)) &&
      (!f.team || incluye(ix.equipo.get(caja?.equipoID ?? -1)?.nombreDeEquipo, f.team)) &&
      (!texto || `${a.titulo} ${a.detalle ?? ""}`.toLowerCase().includes(texto));
  });
}

export function filtrarHerramientas(inv: EstadoHerramienta[], q: string, ix: Ix) {
  const { f, texto } = parseBusqueda(q, CLAVES_HERRAMIENTAS);
  const estado = f.status ? prefijo(ESTADO_ALIAS, f.status) : undefined;
  return inv.filter((h) => {
    const caja = h.cajaID == null ? undefined : ix.caja.get(h.cajaID);
    const o = h.objeto;
    return (!f.status || h.dentro === estado) &&
      (!f.box || incluye(caja?.nombreDeCaja, f.box)) &&
      (!f.team || incluye(ix.equipo.get(caja?.equipoID ?? -1)?.nombreDeEquipo, f.team)) &&
      (!f.category || incluye(o?.categoria, f.category)) &&
      (!f.rfid || incluye(h.etiqueta.epc, f.rfid)) &&
      (!f.holder || incluye(h.custodio?.usuario?.nombreDeUsuario, f.holder)) &&
      (!texto || `${o?.nombreDeObjeto ?? ""} ${o?.categoria ?? ""} ${o?.fabricante ?? ""} ${h.etiqueta.epc}`.toLowerCase().includes(texto));
  });
}

export type Sugerencia = { clave: string; valor: string | null }; // valor null: suggests the qualifier itself

// Autocomplete for the last token of the query: qualifier names, values for `clave:parcial`, or values matching plain text.
export function sugerir(token: string, fuentes: Record<string, { valores: string[] }>): Sugerencia[] {
  const claves = Object.keys(fuentes);
  const i = token.indexOf(":");
  if (i >= 0) {
    const clave = token.slice(0, i).toLowerCase();
    if (!claves.includes(clave)) return [];
    const parcial = token.slice(i + 1).replace(/^"/, "").replace(/"$/, "").toLowerCase();
    return fuentes[clave].valores
      .filter((v) => v.toLowerCase().includes(parcial) && v.toLowerCase() !== parcial)
      .slice(0, 8).map((valor) => ({ clave, valor }));
  }
  const t = token.toLowerCase();
  const porClave = claves.filter((c) => c.startsWith(t)).map((clave): Sugerencia => ({ clave, valor: null }));
  const porValor = t.length < 2 ? [] : claves.flatMap((clave) =>
    fuentes[clave].valores.filter((v) => v.toLowerCase().includes(t)).slice(0, 3).map((valor): Sugerencia => ({ clave, valor })),
  ).slice(0, 6);
  return [...porClave, ...porValor];
}

export function resumenCaja(caja: Caja, inv: EstadoHerramienta[]) {
  const aqui = inv.filter((h) => h.cajaID === caja.cajaID);
  return { dentro: aqui.filter((h) => h.dentro).length, fuera: aqui.filter((h) => h.dentro === false).length };
}

export function enUltimas(iso: string, horas: number, ahora = Date.now()) {
  return ahora - t(iso) <= horas * 3_600_000;
}

const fechaFmt = new Intl.DateTimeFormat("es-MX", { dateStyle: "medium", timeStyle: "short" });
const soloFecha = new Intl.DateTimeFormat("es-MX", { dateStyle: "medium" });
export const fmtFecha = (iso: string) => fechaFmt.format(new Date(iso));
export const fmtDia = (iso: string) => soloFecha.format(new Date(iso));

export function hace(iso: string, ahora = Date.now()) {
  const min = Math.round((ahora - t(iso)) / 60_000);
  if (min < 1) return "justo ahora";
  if (min < 60) return `hace ${min} min`;
  const h = Math.round(min / 60);
  if (h < 24) return `hace ${h} h`;
  return `hace ${Math.round(h / 24)} d`;
}
