"use client";

import { useState } from "react";
import { AgregarUsuario } from "@/components/AgregarUsuario";
import { AccesoUsuario } from "@/components/AccesoUsuario";
import { useData } from "@/components/DataProvider";
import { PerfilUsuario } from "@/components/PerfilUsuario";
import { Avatar, Card, Empty, PageHeader, SearchInput } from "@/components/ui";

export default function Usuarios() {
  const { data, sesion, refresh } = useData();
  const [agregando, setAgregando] = useState(false);
  const [q, setQ] = useState("");
  const [selId, setSelId] = useState<number | null>(data.usuarios[0]?.idUsuario ?? null);
  const lista = data.usuarios.filter((u) => u.nombreDeUsuario.toLowerCase().includes(q.trim().toLowerCase()));
  const sel = data.usuarios.find((u) => u.idUsuario === selId);

  return (
    <>
      <PageHeader title="Usuarios" subtitle="Personas registradas, sus tarjetas, permisos y herramientas a su cargo.">
        {sesion?.rol === "admin" && (
          <button
            type="button"
            onClick={() => setAgregando(true)}
            className="h-10 rounded-card bg-brand-600 px-4 text-sm font-semibold text-white hover:bg-brand-700"
          >
            Agregar usuario
          </button>
        )}
      </PageHeader>
      {agregando && (
        <AgregarUsuario
          onClose={() => setAgregando(false)}
          onCreated={(id) => { setSelId(id); setQ(""); refresh(); }}
        />
      )}
      <div className="grid gap-6 lg:grid-cols-[18rem_1fr]">
        <Card flush>
          <div className="border-b border-line p-3">
            <SearchInput value={q} onChange={setQ} label="Buscar usuario" placeholder="Buscar usuario…" className="" />
          </div>
          {lista.length === 0 ? <Empty>Sin coincidencias.</Empty> : (
            <ul className="divide-y divide-line">
              {lista.map((u) => (
                <li key={u.idUsuario}>
                  <button
                    onClick={() => setSelId(u.idUsuario)}
                    aria-pressed={u.idUsuario === selId}
                    className={`flex w-full items-center gap-3 px-4 py-3 text-left ${u.idUsuario === selId ? "bg-brand-50" : "hover:bg-canvas"}`}
                  >
                    <Avatar nombre={u.nombreDeUsuario} foto={u.fotoDePerfil} />
                    <span className="min-w-0">
                      <span className="block truncate text-sm font-medium">{u.nombreDeUsuario}</span>
                      <span className="block truncate text-xs text-ink-muted">{u.descripcion ?? "—"}</span>
                    </span>
                  </button>
                </li>
              ))}
            </ul>
          )}
        </Card>
        {sel ? (
          <PerfilUsuario u={sel}>{sesion?.rol === "admin" && <AccesoUsuario key={sel.idUsuario} u={sel} />}</PerfilUsuario>
        ) : <Card><Empty>Selecciona un usuario.</Empty></Card>}
      </div>
    </>
  );
}
