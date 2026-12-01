"use client";

import Link from "next/link";
import { useRef, useSyncExternalStore } from "react";

export const REPO = "https://github.com/TEC-Andres/TC1004B.506-reto";
const DOCS = "https://github.com/TEC-Andres/TC1004B.506-docs";

const SIN_VIDEO = "toolnest_no_video";
const CAMBIO = "toolnest-cookies";

function suscribir(avisar: () => void) {
  window.addEventListener(CAMBIO, avisar);
  window.addEventListener("storage", avisar);
  return () => {
    window.removeEventListener(CAMBIO, avisar);
    window.removeEventListener("storage", avisar);
  };
}

// Whether the visitor lets the page load the Vimeo player. false while server rendering.
export function useVideoPermitido() {
  return useSyncExternalStore(suscribir, () => localStorage.getItem(SIN_VIDEO) === null, () => false);
}

export function permitirVideo(si: boolean) {
  if (si) localStorage.removeItem(SIN_VIDEO);
  else localStorage.setItem(SIN_VIDEO, "1");
  window.dispatchEvent(new Event(CAMBIO));
}

const COLUMNAS = [
  { titulo: "Product", enlaces: [["Demo", "/#demo"], ["How it works", "/#how-it-works"], ["Dashboard", "/#dashboard"]] },
  { titulo: "Resources", enlaces: [["GitHub repository", REPO], ["Documentation", DOCS], ["Report an issue", `${REPO}/issues`]] },
];

const enlace = "text-sm font-medium hover:text-brand-600 hover:underline";
const legal = "font-mono text-xs uppercase text-ink-muted hover:text-brand-600 hover:underline";

export function Footer() {
  const dialogo = useRef<HTMLDialogElement>(null);
  const video = useVideoPermitido();

  return (
    <footer className="border-t-2 border-brand-600 bg-canvas">
      <div className="mx-auto grid max-w-6xl grid-cols-2 gap-8 px-4 py-16 sm:px-6 md:grid-cols-4">
        <div className="col-span-2">
          {/* eslint-disable-next-line @next/next/no-img-element -- static SVG, nothing to optimize */}
          <img src="/toolnest.svg" alt="ToolNest" width={1530} height={704} className="h-auto w-40" />
        </div>
        {COLUMNAS.map((c) => (
          <nav key={c.titulo} aria-label={c.titulo} className="border-t border-line pt-6">
            <h2 className="font-mono text-sm uppercase text-ink-muted">{c.titulo}</h2>
            <ul className="mt-4 space-y-3">
              {c.enlaces.map(([texto, href]) => (
                <li key={href}>
                  {href.startsWith("http") ? <a href={href} className={enlace}>{texto}</a> : <Link href={href} className={enlace}>{texto}</Link>}
                </li>
              ))}
            </ul>
          </nav>
        ))}
      </div>
      <div className="border-t border-line">
        <div className="mx-auto flex max-w-6xl flex-wrap items-center gap-x-6 gap-y-3 px-4 py-8 sm:px-6">
          <p className="font-mono text-xs uppercase text-ink-muted">© 2026 ToolNest</p>
          <Link href="/terms" className={legal}>Terms</Link>
          <Link href="/privacy" className={legal}>Privacy</Link>
          <button type="button" onClick={() => dialogo.current?.showModal()} className={legal}>Manage cookies</button>
          {/* shortcut: English only; enable the Spanish option once the page has translations */}
          <label className="ml-auto flex items-center gap-2 text-sm text-ink-muted">
            Language
            <select defaultValue="en" className="rounded-card border border-line bg-surface px-2 py-1 text-ink">
              <option value="en">English</option>
              <option value="es" lang="es" disabled>Español (coming soon)</option>
            </select>
          </label>
        </div>
      </div>

      <dialog ref={dialogo} aria-labelledby="cookies-titulo" className="m-auto w-[min(28rem,calc(100%-2rem))] rounded-card border border-line bg-surface p-6 text-ink backdrop:bg-black/70">
        <h2 id="cookies-titulo" className="text-lg font-semibold">Manage cookies</h2>
        <label className="mt-4 flex gap-3 text-sm">
          <input type="checkbox" checked disabled className="mt-1" />
          <span><strong>Essential (always on).</strong> <code>toolnest_sesion</code> keeps you signed in for up to 12 hours.</span>
        </label>
        <label className="mt-4 flex gap-3 text-sm">
          <input type="checkbox" checked={video} onChange={(e) => permitirVideo(e.target.checked)} className="mt-1 accent-brand-600" />
          <span><strong>Demo video.</strong> Loads the Vimeo player with its “Do Not Track” option. Vimeo may still set cookies needed to play the video.</span>
        </label>
        <form method="dialog" className="mt-6 text-right">
          <button className="rounded-card bg-brand-600 px-4 py-2 text-sm font-semibold text-white">Done</button>
        </form>
      </dialog>
    </footer>
  );
}
