"use client";

import { useEffect, useRef, useState } from "react";
import { cambiarFoto } from "@/lib/api";
import { reducir, TIPOS } from "@/lib/foto";

// The profile picture, or with `portada` the wide banner above it.
export function CambiarFoto({ onClose, onSaved, portada = false }: { onClose: () => void; onSaved: () => void; portada?: boolean }) {
  const dialog = useRef<HTMLDialogElement>(null);
  const [foto, setFoto] = useState<string | null>(null);
  const [error, setError] = useState<string | null>(null);
  const [guardando, setGuardando] = useState(false);

  useEffect(() => dialog.current?.showModal(), []);

  async function elegir(archivo?: File) {
    setFoto(null);
    setError(null);
    if (!archivo) return;
    if (!TIPOS.includes(archivo.type)) return setError("Solo se aceptan imágenes JPG, PNG o WEBP.");
    try {
      setFoto(await (portada ? reducir(archivo, 1200, 240) : reducir(archivo)));
    } catch {
      setError("No se pudo leer esa imagen.");
    }
  }

  async function guardar(e: React.FormEvent) {
    e.preventDefault();
    if (!foto) return;
    setGuardando(true);
    setError(null);
    try {
      await cambiarFoto(foto, portada ? "mi-portada" : "mi-foto");
      onSaved();
      dialog.current?.close();
    } catch (err) {
      setError(err instanceof Error ? err.message : String(err));
      setGuardando(false);
    }
  }

  return (
    <dialog ref={dialog} onClose={onClose} aria-labelledby="foto-titulo" className={`m-auto ${portada ? "w-[min(36rem,calc(100vw-2rem))]" : "w-[min(24rem,calc(100vw-2rem))]"} rounded-card border border-line bg-surface p-5 text-ink shadow-card backdrop:bg-black/40`}>
      <form onSubmit={guardar} className="space-y-4">
        <h2 id="foto-titulo" className="text-lg font-semibold">{portada ? "Portada" : "Foto de perfil"}</h2>

        <label className="block text-sm font-medium">
          Imagen JPG, PNG o WEBP
          <input type="file" accept={TIPOS.join(",")} required onChange={(e) => elegir(e.target.files?.[0])} className="mt-1 w-full rounded-card border border-line bg-surface px-3 py-2 text-sm" />
        </label>
        {foto && (
          // eslint-disable-next-line @next/next/no-img-element -- local data URL preview
          <img src={foto} alt={portada ? "Vista previa de la portada" : "Vista previa de la foto"} className={portada ? "aspect-[5/1] w-full rounded-card object-cover" : "mx-auto h-32 w-32 rounded-full object-cover"} />
        )}

        {error && <p role="alert" className="text-sm text-bad">{error}</p>}

        <div className="flex justify-end gap-2">
          <button type="button" onClick={() => dialog.current?.close()} className="h-10 rounded-card border border-line px-4 text-sm font-medium hover:bg-canvas">
            Cancelar
          </button>
          <button type="submit" disabled={!foto || guardando} className="h-10 rounded-card bg-brand-600 px-4 text-sm font-semibold text-white hover:bg-brand-700 disabled:cursor-not-allowed disabled:opacity-50">
            {guardando ? "Guardando…" : "Guardar"}
          </button>
        </div>
      </form>
    </dialog>
  );
}
