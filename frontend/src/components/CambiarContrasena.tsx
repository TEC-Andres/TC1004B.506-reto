"use client";

import { useEffect, useRef, useState } from "react";
import { cambiarContrasena } from "@/lib/api";

const campo = "mt-1 w-full rounded-card border border-line bg-surface px-3 py-2 text-sm outline-none focus:border-brand-500 focus:ring-2 focus:ring-brand-100";

export function CambiarContrasena({ onClose }: { onClose: () => void }) {
  const dialog = useRef<HTMLDialogElement>(null);
  const [actual, setActual] = useState("");
  const [nueva, setNueva] = useState("");
  const [repetida, setRepetida] = useState("");
  const [error, setError] = useState<string | null>(null);
  const [listo, setListo] = useState(false);
  const [guardando, setGuardando] = useState(false);

  useEffect(() => dialog.current?.showModal(), []);

  async function guardar(e: React.FormEvent) {
    e.preventDefault();
    if (nueva !== repetida) return setError("Las contraseñas nuevas no coinciden.");
    setGuardando(true);
    setError(null);
    try {
      await cambiarContrasena(actual, nueva);
      setListo(true);
    } catch (err) {
      setError(err instanceof Error ? err.message : String(err));
    }
    setGuardando(false);
  }

  return (
    <dialog ref={dialog} onClose={onClose} aria-labelledby="contrasena-titulo" className="m-auto w-[min(24rem,calc(100vw-2rem))] rounded-card border border-line bg-surface p-5 text-ink shadow-card backdrop:bg-black/40">
      <form onSubmit={guardar} className="space-y-4">
        <h2 id="contrasena-titulo" className="text-lg font-semibold">Cambiar contraseña</h2>

        {listo ? (
          <p role="status" className="rounded-card bg-ok-bg px-4 py-3 text-sm text-ok">Contraseña actualizada. Se cerraron tus otras sesiones.</p>
        ) : (
          <>
            <label className="block text-sm font-medium">
              Contraseña actual
              <input type="password" value={actual} onChange={(e) => setActual(e.target.value)} maxLength={128} autoComplete="current-password" required className={campo} />
            </label>
            <label className="block text-sm font-medium">
              Contraseña nueva (mínimo 8)
              <input type="password" value={nueva} onChange={(e) => setNueva(e.target.value)} minLength={8} maxLength={128} autoComplete="new-password" required className={campo} />
            </label>
            <label className="block text-sm font-medium">
              Repite la contraseña nueva
              <input type="password" value={repetida} onChange={(e) => setRepetida(e.target.value)} minLength={8} maxLength={128} autoComplete="new-password" required className={campo} />
            </label>
          </>
        )}

        {error && <p role="alert" className="text-sm text-bad">{error}</p>}

        <div className="flex justify-end gap-2">
          <button type="button" onClick={() => dialog.current?.close()} className="h-10 rounded-card border border-line px-4 text-sm font-medium hover:bg-canvas">
            {listo ? "Cerrar" : "Cancelar"}
          </button>
          {!listo && (
            <button type="submit" disabled={guardando} className="h-10 rounded-card bg-brand-600 px-4 text-sm font-semibold text-white hover:bg-brand-700 disabled:opacity-50">
              {guardando ? "Guardando…" : "Guardar"}
            </button>
          )}
        </div>
      </form>
    </dialog>
  );
}
