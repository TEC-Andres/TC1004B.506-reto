"use client";

import { useState } from "react";
import { cambiarAcceso, cambiarEstatus } from "@/lib/api";
import type { Rol, Usuario } from "@/lib/types";
import { useData } from "./DataProvider";
import { Card } from "./ui";

const campo = "mt-1 w-full rounded-card border border-line bg-surface px-3 py-2 text-sm outline-none focus:border-brand-500 focus:ring-2 focus:ring-brand-100 disabled:opacity-60";

// Admin only: a user's role and, optionally, a new password for them.
export function AccesoUsuario({ u }: { u: Usuario }) {
  const { data, sesion, refresh } = useData();
  const [rol, setRol] = useState<Rol>(u.rol ?? "usuario");
  const [contrasena, setContrasena] = useState("");
  const [mensaje, setMensaje] = useState<{ ok: boolean; texto: string } | null>(null);
  const [guardando, setGuardando] = useState(false);
  const soyYo = String(u.idUsuario) === sesion?.idUsuario;
  // shortcut: status is read from the cards, so a user with no card always shows as active
  const tarjetas = data.rfid.filter((r) => String(r.idUsuario) === String(u.idUsuario));
  const inactiva = tarjetas.length > 0 && !tarjetas.some((r) => r.estatus);

  async function alternarEstatus() {
    if (!inactiva && !confirm(`¿Desactivar la cuenta de ${u.nombreDeUsuario}? Sus tarjetas dejarán de abrir cajas y perderá su contraseña.`)) return;
    setGuardando(true);
    setMensaje(null);
    try {
      await cambiarEstatus(u.idUsuario, inactiva);
      setMensaje({ ok: true, texto: inactiva ? "Cuenta reactivada. Para entrar a la web, escríbele una contraseña nueva." : "Cuenta desactivada." });
      refresh();
    } catch (err) {
      setMensaje({ ok: false, texto: err instanceof Error ? err.message : String(err) });
    }
    setGuardando(false);
  }

  async function guardar(e: React.FormEvent) {
    e.preventDefault();
    setGuardando(true);
    setMensaje(null);
    try {
      await cambiarAcceso(u.idUsuario, rol, contrasena);
      setContrasena("");
      setMensaje({ ok: true, texto: "Acceso actualizado." });
      refresh();
    } catch (err) {
      setMensaje({ ok: false, texto: err instanceof Error ? err.message : String(err) });
    }
    setGuardando(false);
  }

  return (
    <Card title="Rol y acceso">
      {soyYo ? (
        <p className="text-sm text-ink-muted">Eres admin. Otro admin puede cambiar tu rol; tu contraseña se cambia en tu menú.</p>
      ) : (
        <form onSubmit={guardar} className="flex flex-wrap items-end gap-3">
          <label className="block text-sm font-medium">
            Rol
            <select value={rol} onChange={(e) => setRol(e.target.value as Rol)} className={campo}>
              <option value="usuario">Usuario (solo consulta)</option>
              <option value="admin">Admin</option>
            </select>
          </label>
          <label className="block min-w-56 flex-1 text-sm font-medium">
            Nueva contraseña <span className="font-normal text-ink-muted">(opcional)</span>
            <input type="password" value={contrasena} onChange={(e) => setContrasena(e.target.value)} minLength={8} maxLength={128} autoComplete="new-password" className={campo} />
          </label>
          <button type="submit" disabled={guardando} className="h-10 rounded-card bg-brand-600 px-4 text-sm font-semibold text-white hover:bg-brand-700 disabled:opacity-50">
            {guardando ? "Guardando…" : "Guardar"}
          </button>
          <p className="w-full text-xs text-ink-muted">Un admin necesita contraseña para actuar como admin. Si no tiene, escríbele una aquí.</p>
          {mensaje && <p role="status" className={`w-full text-sm ${mensaje.ok ? "text-ok" : "text-bad"}`}>{mensaje.texto}</p>}
          <div className="flex w-full items-center gap-3 border-t border-line pt-3">
            <p className="flex-1 text-sm text-ink-muted">
              {inactiva ? "Cuenta desactivada: sus tarjetas no abren cajas." : "Desactivar apaga sus tarjetas y cierra su sesión web."}
            </p>
            <button type="button" onClick={alternarEstatus} disabled={guardando}
              className={`h-10 rounded-card px-4 text-sm font-semibold disabled:opacity-50 ${inactiva ? "border border-line hover:bg-canvas" : "bg-bad text-white hover:opacity-90"}`}>
              {inactiva ? "Reactivar cuenta" : "Desactivar cuenta"}
            </button>
          </div>
        </form>
      )}
    </Card>
  );
}
