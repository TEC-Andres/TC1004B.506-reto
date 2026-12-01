"use client";

import { useEffect, useState } from "react";
import { entrarConContrasena, entrarConTarjeta, pedirTarjeta } from "@/lib/api";

const SONDEO_MS = 2000;
const campo = "mt-1 w-full rounded-card border border-line bg-surface px-3 py-2 text-sm outline-none focus:border-brand-500 focus:ring-2 focus:ring-brand-100";
const secundario = "h-10 w-full rounded-card border border-line px-4 text-sm font-medium hover:bg-canvas disabled:opacity-50";
const mensaje = (e: unknown) => (e instanceof Error ? e.message : String(e));

export function Login({ onOk }: { onOk: () => void }) {
  const [nombre, setNombre] = useState("");
  const [contrasena, setContrasena] = useState("");
  const [reto, setReto] = useState<string | null>(null); // set while waiting for a card tap
  const [error, setError] = useState<string | null>(null);
  const [enviando, setEnviando] = useState(false);

  useEffect(() => {
    if (!reto) return;
    let activo = true;
    let timer: ReturnType<typeof setTimeout>;
    async function sondear() {
      try {
        const listo = await entrarConTarjeta(reto!);
        if (!activo) return;
        if (listo) return onOk();
        timer = setTimeout(sondear, SONDEO_MS);
      } catch (e) {
        if (!activo) return;
        setError(mensaje(e));
        setReto(null);
      }
    }
    sondear();
    return () => { activo = false; clearTimeout(timer); };
  }, [reto, onOk]);

  async function intentar(accion: () => Promise<void>) {
    setEnviando(true);
    setError(null);
    try {
      await accion();
    } catch (e) {
      setError(mensaje(e));
    }
    setEnviando(false);
  }

  return (
    <div className="flex flex-1 items-center justify-center p-6">
      <form
        onSubmit={(e) => {
          e.preventDefault();
          intentar(async () => { await entrarConContrasena(nombre, contrasena); onOk(); });
        }}
        className="w-full max-w-sm space-y-4 rounded-card border border-line bg-surface p-5 shadow-card"
      >
        <h1 className="text-lg font-semibold text-ink">Iniciar sesión en ToolNest</h1>
        <label className="block text-sm font-medium">
          Nombre de usuario
          <input value={nombre} onChange={(e) => { setNombre(e.target.value); setReto(null); }} maxLength={30} autoComplete="username" required className={campo} />
        </label>
        <label className="block text-sm font-medium">
          Contraseña
          <input type="password" value={contrasena} onChange={(e) => setContrasena(e.target.value)} maxLength={128} autoComplete="current-password" required className={campo} />
        </label>
        {error && <p role="alert" className="text-sm text-bad">{error}</p>}
        <button type="submit" disabled={enviando} className="h-10 w-full rounded-card bg-brand-600 px-4 text-sm font-semibold text-white hover:bg-brand-700 disabled:opacity-50">
          Entrar
        </button>

        <div className="space-y-2 border-t border-line pt-4">
          {reto ? (
            <>
              <p role="status" className="rounded-card bg-canvas px-4 py-3 text-sm">Acerca tu tarjeta al lector de la caja. Puede tardar unos segundos.</p>
              <button type="button" onClick={() => setReto(null)} className={secundario}>Cancelar</button>
            </>
          ) : (
            <>
              <button
                type="button"
                disabled={enviando || !nombre.trim()}
                onClick={() => intentar(async () => setReto(await pedirTarjeta(nombre)))}
                className={secundario}
              >
                Entrar con tarjeta
              </button>
              <p className="text-xs text-ink-muted">Escribe tu nombre primero. Con tarjeta solo puedes consultar.</p>
            </>
          )}
        </div>
      </form>
    </div>
  );
}
