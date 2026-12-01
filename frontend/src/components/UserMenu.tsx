"use client";

import { useState } from "react";
import { cerrarSesion } from "@/lib/api";
import { CambiarContrasena } from "./CambiarContrasena";
import { CambiarFoto } from "./CambiarFoto";
import { useData } from "./DataProvider";
import { Avatar, Icon } from "./ui";

// Photo, name and role at the bottom of the sidebar; opens upwards to sign out.
export function UserMenu() {
  const { sesion, refresh } = useData();
  const [dialogo, setDialogo] = useState<"foto" | "contrasena" | null>(null);
  if (!sesion) return null;

  async function salir() {
    await cerrarSesion();
    refresh();
  }

  return (
    <>
    {dialogo === "contrasena" && <CambiarContrasena onClose={() => setDialogo(null)} />}
    {dialogo === "foto" && <CambiarFoto onClose={() => setDialogo(null)} onSaved={refresh} />}
    <details className="group relative border-t border-white/10 p-3">
      <summary className="flex cursor-pointer list-none items-center gap-3 rounded-md px-2 py-2 hover:bg-white/5 [&::-webkit-details-marker]:hidden">
        <Avatar nombre={sesion.nombre} foto={sesion.foto} />
        <span className="min-w-0 flex-1 leading-tight">
          <span className="block break-words text-sm font-medium">{sesion.nombre}</span>
          <span className="block text-sm text-white/70">{sesion.rol === "admin" ? "Admin" : "Usuario"}</span>
        </span>
        <Icon name="down" className="h-4 w-4 shrink-0 text-white/60 transition-transform group-open:rotate-180" />
      </summary>
      <div className="absolute inset-x-3 bottom-full mb-1 rounded-md border border-line bg-surface p-1 shadow-card">
        {sesion.idUsuario && ([["foto", "Cambiar foto de perfil"], ["contrasena", "Cambiar contraseña"]] as const).map(([cual, texto]) => (
          <button
            key={cual}
            type="button"
            onClick={(e) => { e.currentTarget.closest("details")!.open = false; setDialogo(cual); }}
            className="w-full rounded px-3 py-2 text-left text-sm font-medium text-ink hover:bg-canvas"
          >
            {texto}
          </button>
        ))}
        <button type="button" onClick={salir} className="w-full rounded px-3 py-2 text-left text-sm font-medium text-ink hover:bg-canvas">
          Cerrar sesión
        </button>
      </div>
    </details>
    </>
  );
}
