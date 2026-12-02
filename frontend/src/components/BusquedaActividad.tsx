"use client";

import { Fragment, useId, useMemo, useRef, useState } from "react";
import type { Actividad, EstadoHerramienta } from "@/lib/derive";
import { sugerir } from "@/lib/derive";
import type { Data } from "@/lib/types";
import { Icon } from "./ui";

// Query keys/values stay English (`type:access`); labels and `nombres` are the friendly Spanish text shown in the UI.
export type Filtro = { label: string; icono: Parameters<typeof Icon>[0]["name"]; valores: string[]; nombres?: Record<string, string> };
export type Filtros = Record<string, Filtro>;

const unicos = (xs: (string | null | undefined)[]) => [...new Set(xs.filter((x): x is string => !!x))].sort();

export const filtrosActividad = (feed: Actividad[], d: Data): Filtros => ({
  type: { label: "Tipo", icono: "list", valores: ["access", "inventory", "actuator", "change"], nombres: { access: "Acceso", inventory: "Inventario", actuator: "Actuador", change: "Cambio" } },
  event: { label: "Evento", icono: "refresh", valores: ["entry", "exit", "detection"], nombres: { entry: "Entrada", exit: "Salida", detection: "Detección" } },
  rfid: { label: "RFID", icono: "tool", valores: unicos(feed.map((a) => a.epc)) },
  author: { label: "Autor", icono: "users", valores: unicos(feed.map((a) => a.autor)) },
  team: { label: "Equipo", icono: "home", valores: unicos(d.equipos.map((e) => e.nombreDeEquipo)) },
  box: { label: "Caja", icono: "box", valores: unicos(d.cajas.map((c) => c.nombreDeCaja)) },
});
export const CHIPS_ACTIVIDAD: [string, string][] = [
  ["type:access", "Acceso"], ["type:inventory", "Inventario"], ["type:actuator", "Actuador"], ["type:change", "Cambio"],
  ["event:entry", "Entrada"], ["event:exit", "Salida"],
];

export const filtrosHerramientas = (inv: EstadoHerramienta[], d: Data): Filtros => ({
  status: { label: "Estado", icono: "refresh", valores: ["in", "out", "unread"], nombres: { in: "En caja", out: "Fuera", unread: "Sin lecturas" } },
  box: { label: "Caja", icono: "box", valores: unicos(d.cajas.map((c) => c.nombreDeCaja)) },
  team: { label: "Equipo", icono: "home", valores: unicos(d.equipos.map((e) => e.nombreDeEquipo)) },
  category: { label: "Categoría", icono: "list", valores: unicos(inv.map((h) => h.objeto?.categoria)) },
  rfid: { label: "RFID", icono: "tool", valores: unicos(inv.map((h) => h.etiqueta.epc)) },
  holder: { label: "Retirada por", icono: "users", valores: unicos(inv.map((h) => h.custodio?.usuario?.nombreDeUsuario)) },
});
export const CHIPS_HERRAMIENTAS: [string, string][] = [["status:in", "En caja"], ["status:out", "Fuera"], ["status:unread", "Sin lecturas"]];

// shortcut: completes the last token only (no mid-text caret); fine for short queries.
const ULTIMO_TOKEN = /(?:[^\s"]|"[^"]*"?)+$/;
const QUALIFICADOR = /(\w+:)("[^"]*"?|\S*)/g;
const citar = (v: string) => (/\s/.test(v) ? `"${v}"` : v);
const chipBase = "rounded-full border px-3 py-1 font-medium";

// Same text as the input, invisible, with the value of every known qualifier highlighted (like GitHub's search bar).
function Resaltado({ texto, claves }: { texto: string; claves: string[] }) {
  const partes: React.ReactNode[] = [];
  let desde = 0;
  for (const m of texto.matchAll(QUALIFICADOR)) {
    if (!claves.includes(m[1].slice(0, -1).toLowerCase()) || !m[2]) continue;
    const i = m.index!;
    partes.push(<Fragment key={i}>{texto.slice(desde, i + m[1].length)}<mark className="rounded-sm bg-brand-100 text-transparent">{m[2]}</mark></Fragment>);
    desde = i + m[0].length;
  }
  partes.push(texto.slice(desde));
  return <>{partes}</>;
}

// GitHub-style search bar: qualifier autocomplete, highlighted values and toggle chips. Filtering itself lives in derive.ts.
export function BusquedaFiltros({ value, onChange, filtros, chips, placeholder, label }: {
  value: string; onChange: (v: string) => void; filtros: Filtros; chips: [string, string][]; placeholder: string; label: string;
}) {
  const id = useId();
  const fondo = useRef<HTMLDivElement>(null);
  const [abierto, setAbierto] = useState(false);
  const [activo, setActivo] = useState(0);

  const claves = useMemo(() => Object.keys(filtros), [filtros]);
  const token = value.match(ULTIMO_TOKEN)?.[0] ?? "";
  const opciones = useMemo(() => sugerir(token, filtros), [token, filtros]);
  const visible = abierto && opciones.length > 0;

  function aceptar(i: number) {
    const o = opciones[i];
    if (!o) return;
    onChange(value.slice(0, value.length - token.length) + (o.valor == null ? `${o.clave}:` : `${o.clave}:${citar(o.valor)} `));
    setActivo(0);
  }

  function teclas(e: React.KeyboardEvent) {
    if (e.key === "Escape") return setAbierto(false);
    if (!visible) return;
    if (e.key === "ArrowDown" || e.key === "ArrowUp") {
      e.preventDefault();
      setActivo((a) => (a + (e.key === "ArrowDown" ? 1 : opciones.length - 1)) % opciones.length);
    } else if (e.key === "Enter" || e.key === "Tab") {
      e.preventDefault();
      aceptar(activo);
    }
  }

  const alternar = (f: string) => onChange((value.includes(f) ? value.replace(f, "") : `${value} ${f}`).replace(/\s+/g, " ").trimStart());

  return (
    <div className="mb-4 space-y-2">
      <div className="relative w-full sm:max-w-xl">
        <div className="relative rounded-card bg-surface">
          <div ref={fondo} aria-hidden className="pointer-events-none absolute inset-0 overflow-hidden whitespace-pre border border-transparent px-3 text-sm leading-10 text-transparent">
            <Resaltado texto={value} claves={claves} />
          </div>
          <input
            type="text"
            role="combobox"
            aria-label={label}
            aria-expanded={visible}
            aria-controls={`${id}-lista`}
            aria-autocomplete="list"
            aria-activedescendant={visible ? `${id}-${activo}` : undefined}
            autoComplete="off"
            spellCheck={false}
            value={value}
            onChange={(e) => { onChange(e.target.value); setAbierto(true); setActivo(0); }}
            onScroll={(e) => { if (fondo.current) fondo.current.scrollLeft = e.currentTarget.scrollLeft; }}
            onFocus={() => setAbierto(true)}
            onBlur={() => setAbierto(false)}
            onKeyDown={teclas}
            placeholder={placeholder}
            className="relative h-10 w-full rounded-card border border-line bg-transparent px-3 text-sm outline-none placeholder:text-ink-faint focus:border-brand-500 focus:ring-2 focus:ring-brand-100"
          />
        </div>
        {visible && (
          <ul id={`${id}-lista`} role="listbox" className="absolute left-0 right-0 top-full z-20 mt-1 max-h-72 overflow-y-auto rounded-card border border-line bg-surface py-1 shadow-lg">
            {opciones.map((o, i) => (
              <li
                key={`${o.clave}:${o.valor}`}
                id={`${id}-${i}`}
                role="option"
                aria-selected={i === activo}
                onMouseDown={(e) => { e.preventDefault(); aceptar(i); }} // keeps focus in the input
                onMouseEnter={() => setActivo(i)}
                className={`flex cursor-pointer items-center gap-3 px-3 py-2 text-sm ${i === activo ? "bg-canvas" : ""}`}
              >
                <Icon name={filtros[o.clave].icono} className="h-4 w-4 shrink-0 text-ink-muted" />
                <span className="min-w-0 flex-1 truncate">{o.valor == null ? filtros[o.clave].label : filtros[o.clave].nombres?.[o.valor] ?? o.valor}</span>
                <span className="shrink-0 text-xs text-ink-muted">{o.valor == null ? <code>{o.clave}:</code> : filtros[o.clave].label}</span>
              </li>
            ))}
          </ul>
        )}
      </div>
      <div className="flex flex-wrap items-center gap-2 text-sm">
        {chips.map(([f, nombre]) => (
          <button key={f} type="button" aria-pressed={value.includes(f)} onClick={() => alternar(f)}
            className={`${chipBase} ${value.includes(f) ? "border-brand-600 bg-brand-600 text-white" : "border-line text-ink hover:bg-canvas"}`}>
            {nombre}
          </button>
        ))}
        {value && <button type="button" onClick={() => onChange("")} className="px-2 py-1 text-ink-muted hover:text-ink hover:underline">Limpiar</button>}
      </div>
    </div>
  );
}
