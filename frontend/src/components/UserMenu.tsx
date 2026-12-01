"use client";

import Link from "next/link";
import { cerrarSesion } from "@/lib/api";
import { useData } from "./DataProvider";
import { Avatar, Icon } from "./ui";

// Photo and name at the bottom of the sidebar: links to the profile, with sign out beside it.
export function UserMenu({ activo, onNavigate }: { activo: boolean; onNavigate: () => void }) {
  const { sesion, refresh } = useData();
  if (!sesion) return null;

  async function salir() {
    await cerrarSesion();
    refresh();
  }

  return (
    <div className="flex items-center gap-1 border-t border-line p-3">
      <Link
        href="/perfil"
        onClick={onNavigate}
        aria-current={activo ? "page" : undefined}
        className={`flex min-w-0 flex-1 items-center gap-3 rounded-card p-2 ${activo ? "bg-line" : "hover:bg-line/60"}`}
      >
        <Avatar nombre={sesion.nombre} foto={sesion.foto} />
        <span className="min-w-0 leading-tight">
          <span className="block break-words text-sm font-medium">{sesion.nombre}</span>
          <span className="block text-xs text-ink-muted">Ver perfil</span>
        </span>
      </Link>
      <button type="button" onClick={salir} aria-label="Cerrar sesión" title="Cerrar sesión" className="rounded-card p-2 text-ink-muted hover:bg-line/60 hover:text-ink">
        <Icon name="logout" />
      </button>
    </div>
  );
}
