"use client";

import { useState } from "react";
import { Icon } from "./ui";

// Made-up events, to show the kind of activity a box records.
const EVENTOS = [
  ["unlock", "box opened", "by Alex", "Box A"],
  ["tool", "tool taken", "by Alex", "Torque wrench"],
  ["refresh", "tool returned", "by Sam", "Multimeter"],
  ["lock", "access denied", "unknown card", "Box B"],
  ["bell", "alarm raised", "forced opening", "Box A"],
] as const;

// Endless strip of activity cells. The list is drawn twice so the loop has no seam.
export function Cinta() {
  const [pausada, setPausada] = useState(false);

  return (
    <section aria-label="Example activity" className="relative border-b border-line py-16">
      <div className="overflow-hidden border-y border-line bg-canvas [mask-image:linear-gradient(90deg,transparent,black_12%,black_88%,transparent)] motion-reduce:overflow-x-auto">
        <div style={{ animationPlayState: pausada ? "paused" : "running" }} className="flex w-max motion-safe:animate-[desfilar_40s_linear_infinite]">
          {[false, true].map((copia) => (
            <ul key={String(copia)} aria-hidden={copia} className={`flex ${copia ? "motion-reduce:hidden" : ""}`}>
              <li className="w-72 border-r border-line bg-surface px-7 py-6">
                <p className="font-mono text-3xl text-brand-600">RFID</p>
                <p className="mt-1 font-mono text-sm text-ink-muted">one tag for every tool</p>
              </li>
              {EVENTOS.map(([icono, evento, quien, donde]) => (
                <li key={evento} className="w-80 border-r border-line px-7 py-6 text-sm">
                  <p className="flex items-center gap-3">
                    <span className="flex h-7 w-7 items-center justify-center rounded-card bg-brand-50 text-brand-600"><Icon name={icono} className="h-4 w-4" /></span>
                    <span><span className="font-medium">{evento}</span> <span className="text-ink-muted">{quien}</span></span>
                  </p>
                  <p className="mt-3 text-ink-muted">{donde} · example</p>
                </li>
              ))}
            </ul>
          ))}
        </div>
      </div>
      <button
        type="button"
        onClick={() => setPausada(!pausada)}
        aria-label={pausada ? "Play activity strip" : "Pause activity strip"}
        className="absolute right-6 top-1/2 flex h-10 w-10 -translate-y-1/2 items-center justify-center rounded-full border border-line bg-surface text-xs text-ink-muted motion-reduce:hidden"
      >
        {pausada ? "▶" : "❚❚"}
      </button>
    </section>
  );
}
