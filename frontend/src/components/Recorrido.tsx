"use client";

import { useState } from "react";
import type { Tono } from "@/lib/derive";
import { Marco } from "./Marco";
import { Badge, Icon } from "./ui";

const NAV = [["home", "Overview"], ["box", "Boxes"], ["tool", "Tools"], ["users", "Users"], ["list", "Activity"], ["chat", "AI assistant"]] as const;

type Fila = [titulo: string, detalle: string, tono: Tono, estado: string];
type Paso = { pildora: string; vista: (typeof NAV)[number][1]; titulo: string; texto: string; filas: Fila[] };

// The rows are made-up examples; the first one is the item shown in the side panel.
const PASOS: Paso[] = [
  {
    pildora: "Tag your tools", vista: "Tools", titulo: "Register a tool in under a minute",
    texto: "Put an RFID tag on anything. Bring it close to the reader, give it a name, and the box starts tracking it.",
    filas: [["Cordless drill", "New tag detected", "warn", "Needs a name"], ["Torque wrench", "Box A", "ok", "Registered"], ["Multimeter", "Box B", "ok", "Registered"]],
  },
  {
    pildora: "Open with your card", vista: "Boxes", titulo: "Every access has a name on it",
    texto: "Authorized people scan their credential to open the box.",
    filas: [["Box A", "Card of Alex", "ok", "Authorized"], ["Box B", "Card of Sam", "ok", "Authorized"], ["Box A", "Unknown card", "bad", "Denied"]],
  },
  {
    pildora: "Take and return", vista: "Activity", titulo: "The inventory updates by itself",
    texto: "The reader inside notices what leaves the box and what comes back.",
    filas: [["Torque wrench", "Taken from Box A", "warn", "Out"], ["Multimeter", "Returned to Box B", "ok", "In box"], ["Cordless drill", "Returned to Box A", "ok", "In box"]],
  },
  {
    pildora: "Check who has it", vista: "Users", titulo: "See what is out and who took it",
    texto: "Open the dashboard in your browser to follow each tool back to a person.",
    filas: [["Alex", "Holding Torque wrench", "warn", "1 tool"], ["Sam", "Nothing pending", "ok", "0 tools"], ["Robin", "Nothing pending", "ok", "0 tools"]],
  },
  {
    pildora: "Stay protected", vista: "Overview", titulo: "When someone forces it open",
    texto: "An opening without valid authentication triggers a notification, a physical alarm and blinking lights inside the box.",
    filas: [["Box A", "Forced opening", "bad", "Alarm on"], ["Box B", "Locked", "ok", "Secure"], ["Box C", "Locked", "ok", "Secure"]],
  },
  {
    pildora: "Ask the assistant", vista: "AI assistant", titulo: "Ask about your boxes",
    texto: "Type a question about your boxes and keep a history of the answers.",
    filas: [["Where is the torque wrench?", "Alex took it from Box A", "ok", "Answered"], ["Who opened Box B today?", "Sam, with their card", "ok", "Answered"], ["Is any box in alarm?", "No alarms right now", "ok", "Answered"]],
  },
];

const pildora = "relative overflow-hidden rounded-full border px-4 py-2 text-sm font-medium";

export function Recorrido({ children }: { children: React.ReactNode }) {
  const [activo, setActivo] = useState(0);
  const [pausado, setPausado] = useState(false);
  const [quieto, setQuieto] = useState(false); // corner squares: only the Pause button stops them
  const paso = PASOS[activo];
  const [nombre, detalle, tono, estado] = paso.filas[0];
  const elegir = (i: number) => { setActivo(i); setPausado(true); };

  return (
    <>
      <Marco quieto={quieto}>
        <div className="mx-auto max-w-5xl px-4 py-16 sm:px-6">
          <div className="mb-10 text-center">{children}</div>
        <div className="overflow-hidden rounded-xl border border-l-4 border-line border-l-brand-500 bg-surface text-sm shadow-card md:grid md:grid-cols-[11rem_1fr_16rem]">
          <ul aria-label="Preview views" className="hidden space-y-1 border-r border-line bg-canvas p-3 md:block">
            {NAV.map(([icono, vista]) => (
              <li key={vista}>
                <button
                  type="button"
                  aria-pressed={vista === paso.vista}
                  onClick={() => elegir(PASOS.findIndex((p) => p.vista === vista))}
                  className={`flex w-full items-center gap-2 rounded-card px-3 py-2 text-left ${vista === paso.vista ? "bg-line font-semibold" : "text-ink-muted hover:bg-line/60 hover:text-ink"}`}
                >
                  <Icon name={icono} className="h-4 w-4" /> {vista}
                </button>
              </li>
            ))}
          </ul>

          <div>
            <p className="border-b border-line px-5 py-3 font-semibold">{paso.vista} <span className="font-normal text-ink-muted">· example data</span></p>
            <ul className="space-y-1 p-3">
              {paso.filas.map(([t, d, tn, e], i) => (
                <li key={`${paso.pildora} ${t} ${d}`} className={`flex items-center justify-between gap-3 rounded-card px-3 py-3 ${i === 0 ? "bg-canvas" : ""}`}>
                  <span>
                    <span className="block font-medium">{t}</span>
                    <span className="block text-xs text-ink-muted">{d}</span>
                  </span>
                  <Badge tono={tn}>{e}</Badge>
                </li>
              ))}
            </ul>
          </div>

          <div className="flex min-h-72 flex-col gap-3 border-t border-line p-5 md:border-l md:border-t-0">
            <div>
              <h3 className="text-base font-semibold">{paso.titulo}</h3>
              <p className="mt-3 text-ink-muted">{paso.texto}</p>
            </div>
            <div className="mt-auto rounded-card border border-line">
              <p className="border-b border-line bg-canvas px-4 py-2 font-medium">{nombre}</p>
              <p className="flex items-center justify-between gap-3 px-4 py-3 text-ink-muted">{detalle} <Badge tono={tono}>{estado}</Badge></p>
            </div>
          </div>
        </div>
        </div>
      </Marco>
      <div className="flex flex-wrap justify-center gap-2 border-t border-line px-4 py-6">
        {PASOS.map((p, i) => (
          <button
            key={p.pildora}
            type="button"
            aria-pressed={i === activo}
            onClick={() => elegir(i)}
            className={`${pildora} ${i === activo ? "border-brand-500 bg-surface text-ink" : "border-transparent bg-canvas text-ink-muted hover:text-ink"}`}
          >
            {/* the filling bar is the timer: when its animation ends, the next step shows. None with reduced motion. */}
            {i === activo && (
              <span
                aria-hidden
                onAnimationEnd={() => setActivo((i + 1) % PASOS.length)}
                style={{ animationPlayState: pausado ? "paused" : "running" }}
                className="absolute inset-0 origin-left bg-brand-100 motion-safe:animate-[llenar_6s_linear_forwards] motion-reduce:scale-x-100"
              />
            )}
            <span className="relative">{p.pildora}</span>
          </button>
        ))}
        <button type="button" onClick={() => { setPausado(!pausado); setQuieto(!pausado); }} className={`${pildora} border-line motion-reduce:hidden`}>
          {pausado ? "▶ Play" : "❚❚ Pause"}
        </button>
      </div>
    </>
  );
}
