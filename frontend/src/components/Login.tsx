"use client";

import { useState } from "react";
import { entrarConContrasena } from "@/lib/api";
import { Rejilla } from "./Rejilla";

const campo = "mt-1 w-full rounded-card border border-line bg-surface px-3 py-2 text-sm outline-none focus:border-brand-500 focus:ring-2 focus:ring-brand-100";

export function Login({ onOk }: { onOk: () => void }) {
  const [nombre, setNombre] = useState("");
  const [contrasena, setContrasena] = useState("");
  const [error, setError] = useState<string | null>(null);
  const [enviando, setEnviando] = useState(false);

  async function entrar(e: React.FormEvent) {
    e.preventDefault();
    setEnviando(true);
    setError(null);
    try {
      await entrarConContrasena(nombre, contrasena);
      onOk();
    } catch (err) {
      setError(err instanceof Error ? err.message : String(err));
    }
    setEnviando(false);
  }

  return (
    <div className="cuadricula relative isolate flex flex-1 flex-col items-center justify-center gap-4 overflow-hidden p-6">
      <Rejilla />
      {/* eslint-disable-next-line @next/next/no-img-element -- static SVG, nothing to optimize */}
      <img src="/toolnest.svg" alt="ToolNest" width={1530} height={704} className="h-24 w-auto" />
      <form onSubmit={entrar} className="w-full max-w-sm space-y-4 rounded-card border border-line bg-surface p-3 shadow-card">
        <h1 className="text-lg font-semibold text-ink">Iniciar sesión en ToolNest</h1>
        <label className="block text-sm font-medium">
          Nombre de usuario
          <input value={nombre} onChange={(e) => setNombre(e.target.value)} maxLength={30} autoComplete="username" required className={campo} />
        </label>
        <label className="block text-sm font-medium">
          Contraseña
          <input type="password" value={contrasena} onChange={(e) => setContrasena(e.target.value)} maxLength={128} autoComplete="current-password" required className={campo} />
        </label>
        {error && <p role="alert" className="text-sm text-bad">{error}</p>}
        <button type="submit" disabled={enviando} className="h-10 w-full rounded-card bg-brand-600 px-4 text-sm font-semibold text-white hover:bg-brand-700 disabled:opacity-50">
          Entrar
        </button>
      </form>
    </div>
  );
}
