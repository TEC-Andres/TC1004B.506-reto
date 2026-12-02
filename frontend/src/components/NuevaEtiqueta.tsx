"use client";

import { useState } from "react";
import { crearEtiqueta } from "@/lib/api";
import { useData } from "./DataProvider";

// A tag the boxes read that isn't registered: offers to save it with a common name (admins only,
// like every other write). "Ahora no" hides that tag until the page reloads.
export function NuevaEtiqueta() {
  const { data, ix, sesion, refresh } = useData();
  const [omitidas, setOmitidas] = useState<Set<string>>(new Set());
  const [nombre, setNombre] = useState("");
  const [error, setError] = useState<string | null>(null);
  const [guardando, setGuardando] = useState(false);

  // eventosInventario comes newest first, so this is the latest unknown tag
  const epc = sesion?.rol === "admin"
    ? data.eventosInventario.find((e) => !ix.etiqueta.has(e.epcLeido) && !omitidas.has(e.epcLeido))?.epcLeido
    : undefined;
  if (!epc) return null;

  const omitir = () => {
    setOmitidas((s) => new Set(s).add(epc));
    setNombre("");
    setError(null);
  };

  async function guardar(e: React.FormEvent) {
    e.preventDefault();
    if (!epc || !nombre.trim()) return;
    setGuardando(true);
    setError(null);
    try {
      await crearEtiqueta(epc, nombre.trim());
      setNombre("");
      refresh(); // the tag is now in data.etiquetas, so the next unknown one (if any) shows
    } catch (err) {
      setError(err instanceof Error ? err.message : String(err));
    } finally {
      setGuardando(false);
    }
  }

  return (
    <form
      onSubmit={guardar}
      role="alertdialog"
      aria-labelledby="nueva-etiqueta-titulo"
      className="fixed bottom-4 right-4 z-50 w-[min(24rem,calc(100vw-2rem))] space-y-3 rounded-card border border-line bg-surface p-4 text-ink shadow-card"
    >
      <h2 id="nueva-etiqueta-titulo" className="font-semibold">¿Quieres agregar esta nueva etiqueta?</h2>
      <p className="text-sm">
        Etiqueta: <span className="break-all font-mono">{epc}</span>
      </p>
      <label className="block text-sm font-medium">
        Nombre común:
        <input
          value={nombre}
          onChange={(e) => setNombre(e.target.value)}
          maxLength={255}
          required
          className="mt-1 w-full rounded-card border border-line bg-surface px-3 py-2 text-sm outline-none focus:border-brand-500 focus:ring-2 focus:ring-brand-100"
        />
      </label>
      {error && <p role="alert" className="text-sm text-bad">{error}</p>}
      <div className="flex justify-end gap-2">
        <button type="button" onClick={omitir} className="h-9 rounded-card border border-line px-3 text-sm font-medium hover:bg-canvas">
          Ahora no
        </button>
        <button type="submit" disabled={!nombre.trim() || guardando} className="h-9 rounded-card bg-brand-600 px-3 text-sm font-semibold text-white hover:bg-brand-700 disabled:cursor-not-allowed disabled:opacity-50">
          {guardando ? "Guardando…" : "Agregar"}
        </button>
      </div>
    </form>
  );
}
