"use client";

import { useEffect, useState } from "react";
import Markdown from "react-markdown";
import remarkGfm from "remark-gfm";
import { guardarReadme, leerReadme } from "@/lib/api";
import type { Usuario } from "@/lib/types";
import { Card, Empty } from "./ui";

const boton = "h-8 rounded-card border border-line px-3 text-xs font-semibold hover:bg-canvas disabled:opacity-50";

// react-markdown ignores raw HTML and unsafe links; images are dropped too, so a README never loads anything from elsewhere.
const Vista = ({ texto }: { texto: string }) => (
  <div className="readme"><Markdown remarkPlugins={[remarkGfm]} disallowedElements={["img"]}>{texto}</Markdown></div>
);
const pestana = (activa: boolean) => `h-8 rounded-card px-3 text-xs font-semibold ${activa ? "bg-canvas text-ink" : "text-ink-muted hover:text-ink"}`;

// A user's README.md from the bucket, safe to show anyone's.
export function Readme({ idUsuario, editable = false }: { idUsuario: Usuario["idUsuario"]; editable?: boolean }) {
  const [texto, setTexto] = useState<string | null | undefined>(undefined); // undefined = loading
  const [borrador, setBorrador] = useState<string | null>(null); // null = not editing
  const [previa, setPrevia] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const [guardando, setGuardando] = useState(false);

  useEffect(() => {
    let vigente = true;
    leerReadme(idUsuario).then(
      (t) => vigente && setTexto(t),
      (e) => vigente && (setTexto(null), setError(e instanceof Error ? e.message : String(e))),
    );
    return () => { vigente = false; };
  }, [idUsuario]);

  async function guardar(e: React.FormEvent) {
    e.preventDefault();
    if (borrador === null) return;
    setGuardando(true);
    setError(null);
    try {
      await guardarReadme(borrador);
      setTexto(borrador.trim() ? borrador : null);
      setBorrador(null);
    } catch (err) {
      setError(err instanceof Error ? err.message : String(err));
    }
    setGuardando(false);
  }

  const accion = editable && borrador === null && texto !== undefined && (
    <button type="button" onClick={() => { setBorrador(texto ?? ""); setPrevia(false); setError(null); }} className={boton}>Editar</button>
  );

  return (
    <Card title="README.md" action={accion}>
      {borrador !== null ? (
        <form onSubmit={guardar} className="space-y-3">
          <div className="flex items-center gap-1" role="group" aria-label="Modo del editor">
            <button type="button" aria-pressed={!previa} onClick={() => setPrevia(false)} className={pestana(!previa)}>Escribir</button>
            <button type="button" aria-pressed={previa} onClick={() => setPrevia(true)} className={pestana(previa)}>Vista previa</button>
            <span className="ml-auto text-xs text-ink-muted">Markdown, sin imágenes. Vacío lo quita.</span>
          </div>
          {previa ? (
            <div className="min-h-64 rounded-card border border-line px-4 py-3">
              {borrador.trim() ? <Vista texto={borrador} /> : <p className="text-sm text-ink-muted">Nada que mostrar.</p>}
            </div>
          ) : (
            <textarea value={borrador} onChange={(e) => setBorrador(e.target.value)} rows={12} autoFocus aria-label="README en Markdown"
              className="min-h-64 w-full rounded-card border border-line bg-surface px-3 py-2 font-mono text-sm outline-none focus:border-brand-500 focus:ring-2 focus:ring-brand-100" />
          )}
          {error && <p role="alert" className="text-sm text-bad">{error}</p>}
          <div className="flex justify-end gap-2">
            <button type="button" onClick={() => setBorrador(null)} className={boton}>Cancelar</button>
            <button type="submit" disabled={guardando} className="h-8 rounded-card bg-brand-600 px-3 text-xs font-semibold text-white hover:bg-brand-700 disabled:opacity-50">
              {guardando ? "Guardando…" : "Guardar"}
            </button>
          </div>
        </form>
      ) : texto === undefined ? (
        <p className="text-sm text-ink-muted">Cargando…</p>
      ) : texto ? (
        <Vista texto={texto} />
      ) : (
        <>
          <Empty>{editable ? "Aún no tienes README. Cuéntale al equipo quién eres." : "Sin README."}</Empty>
          {error && <p role="alert" className="text-center text-sm text-bad">{error}</p>}
        </>
      )}
    </Card>
  );
}
