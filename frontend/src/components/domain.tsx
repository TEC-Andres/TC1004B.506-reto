"use client";

// ToolNest-specific pieces reused across pages.
import Link from "next/link";
import { useEffect, useState } from "react";
import type { Actividad, EstadoHerramienta, Ix } from "@/lib/derive";
import { fmtFecha, hace } from "@/lib/derive";
import type { Caja, Usuario } from "@/lib/types";
import { Badge, Empty, Icon } from "./ui";

// usuario: who unlocked it (usuarioEnUso), shown while the box is open. online: backend /pulso.
export function CajaFlags({ caja, usuario, online }: { caja: Caja; usuario?: Usuario | null; online?: boolean }) {
  return (
    <div className="flex flex-wrap gap-2">
      {online !== undefined && (
        <Badge tono={online ? "ok" : "bad"}>
          <span aria-hidden className={`h-2 w-2 rounded-full ${online ? "bg-current" : "border border-current"}`} />
          {online ? "En línea" : "Apagada"}
        </Badge>
      )}
      <Badge tono={caja.estaBloqueada ? "ok" : "warn"}>
        <Icon name={caja.estaBloqueada ? "lock" : "unlock"} className="h-3.5 w-3.5" />
        {caja.estaBloqueada ? "Bloqueada" : usuario ? `En uso por ${usuario.nombreDeUsuario}` : "Abierta"}
      </Badge>
      <Badge tono="neutral">
        <Icon name="light" className="h-3.5 w-3.5" />
        {caja.tieneLucesEncendidas ? "Luces encendidas" : "Luces apagadas"}
      </Badge>
      {caja.estaActivaProtocoloDeAlarma && (
        <Badge tono="bad">
          <Icon name="bell" className="h-3.5 w-3.5" />
          Alarma activa
        </Badge>
      )}
    </div>
  );
}

const COORDS = /^\s*(-?\d+(?:\.\d+)?)\s*,\s*(-?\d+(?:\.\d+)?)\s*$/;
const ciudades = new Map<string, Promise<string>>();

// shortcut: Nominatim (free, ~1 req/s, no key) and assumes POINT x = latitude; use your own geocoder if traffic grows.
function ciudadDe(lat: number, lon: number) {
  const k = `${lat},${lon}`;
  if (!ciudades.has(k)) {
    ciudades.set(k, fetch(`https://nominatim.openstreetmap.org/reverse?format=jsonv2&zoom=10&accept-language=es&lat=${lat}&lon=${lon}`)
      .then((r) => r.json())
      .then((j) => {
        const a = j.address ?? {};
        return [a.city ?? a.town ?? a.village ?? a.municipality ?? a.county, a.state].filter(Boolean).join(", ") || `${lat}, ${lon}`;
      })
      .catch(() => { ciudades.delete(k); return `${lat}, ${lon}`; }));
  }
  return ciudades.get(k)!;
}

// Text locations pass through; "lat, lon" (what the backend sends for the POINT column) becomes "Ciudad, Estado".
// shortcut: every box without a location is shown in Monterrey; store localizacionAproximada per box if they move.
export function Ubicacion({ valor, vacio = "Monterrey, Nuevo León" }: { valor: string | null; vacio?: string }) {
  const [ciudad, setCiudad] = useState<{ valor: string; texto: string } | null>(null);
  const m = valor?.match(COORDS);
  useEffect(() => {
    if (!m) return;
    let vivo = true;
    let [a, b] = [Number(m[1]), Number(m[2])];
    if (Math.abs(a) > 90) [a, b] = [b, a]; // first value can't be a latitude
    ciudadDe(a, b).then((texto) => vivo && setCiudad({ valor: valor!, texto }));
    return () => { vivo = false; };
  }, [valor]); // eslint-disable-line react-hooks/exhaustive-deps -- m derives from valor
  if (!valor) return <>{vacio}</>;
  return <>{m ? (ciudad?.valor === valor ? ciudad.texto : "Buscando ciudad…") : valor}</>;
}

export function CajaLink({ id, ix }: { id: number | null; ix: Ix }) {
  const caja = id == null ? null : ix.caja.get(id);
  if (!caja) return <span className="text-ink-muted">—</span>;
  return <Link href={`/cajas/${caja.cajaID}`} className="font-medium text-brand-600 hover:underline">{caja.nombreDeCaja}</Link>;
}

export function EstadoHerramientaBadge({ h }: { h: EstadoHerramienta }) {
  if (h.dentro == null) return <Badge>Sin lecturas</Badge>;
  return h.dentro ? <Badge tono="ok">En caja</Badge> : <Badge tono="warn">Fuera</Badge>;
}

const tipoLabel = { acceso: "Acceso", inventario: "Inventario", actuador: "Actuador", historial: "Cambio" } as const;
const dot = { ok: "bg-ok", warn: "bg-warn", bad: "bg-bad", neutral: "bg-ink-faint" } as const;

const POR_PAGINA = 15;
const pagBtn = "rounded-md border border-line px-3 py-1 text-sm font-medium hover:bg-canvas disabled:opacity-50 disabled:hover:bg-transparent";

// GitHub-commits-style paging: "1-15 de X elementos" with Anterior / Siguiente.
export function ActividadPaginada({ items, ix, showCaja }: { items: Actividad[]; ix: Ix; showCaja?: boolean }) {
  const [pag, setPag] = useState(0);
  const paginas = Math.max(1, Math.ceil(items.length / POR_PAGINA));
  const p = Math.min(pag, paginas - 1); // data can shrink after a refresh
  const desde = p * POR_PAGINA;
  const hasta = Math.min(desde + POR_PAGINA, items.length);
  return (
    <>
      <ActividadList items={items.slice(desde, hasta)} ix={ix} showCaja={showCaja} />
      {items.length > 0 && (
        <nav aria-label="Paginación" className="flex items-center justify-between border-t border-line px-5 py-3">
          <span className="text-sm text-ink-muted">{desde + 1}-{hasta} de {items.length} elementos</span>
          <div className="flex gap-2">
            <button type="button" className={pagBtn} disabled={p === 0} onClick={() => setPag(p - 1)}>Anterior</button>
            <button type="button" className={pagBtn} disabled={p >= paginas - 1} onClick={() => setPag(p + 1)}>Siguiente</button>
          </div>
        </nav>
      )}
    </>
  );
}

export function ActividadList({ items, ix, showCaja = true }: { items: Actividad[]; ix: Ix; showCaja?: boolean }) {
  if (items.length === 0) return <Empty>Sin actividad registrada.</Empty>;
  return (
    <ul className="divide-y divide-line">
      {items.map((a) => (
        <li key={a.key} className="flex gap-3 px-5 py-3">
          <span aria-hidden className={`mt-1.5 h-2.5 w-2.3 shrink-0 rounded-full ${dot[a.tono]}`} />
          <div className="min-w-0 flex-1">
            <p className="text-sm font-medium text-ink">{a.titulo}</p>
            <p className="mt-0.5 text-xs text-ink-muted">
              {tipoLabel[a.tipo]}
              {showCaja && a.cajaID != null && <> · <CajaLink id={a.cajaID} ix={ix} /></>}
              {a.detalle && <> · {a.detalle}</>}
            </p>
          </div>
          <time dateTime={a.fecha} title={fmtFecha(a.fecha)} className="shrink-0 text-xs text-ink-muted">
            {hace(a.fecha)}
          </time>
        </li>
      ))}
    </ul>
  );
}
