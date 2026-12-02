"use client";

import Link from "next/link";
import { accesosDe, fmtDia, fmtFecha, hace } from "@/lib/derive";
import type { Usuario } from "@/lib/types";
import { useData } from "./DataProvider";
import { CajaLink } from "./domain";
import { Readme } from "./Readme";
import { Avatar, Badge, Card, Empty, Estado, Stat, Stats, td, th } from "./ui";

// Everything about one person, for /usuarios and /perfil. `acciones` sit in the header, `children` under the counts;
// `editable` lets the person edit their README.
export function PerfilUsuario({ u, acciones, children, editable = false }: { u: Usuario; acciones?: React.ReactNode; children?: React.ReactNode; editable?: boolean }) {
  const { data, ix, inv } = useData();
  const tarjetas = data.rfid.filter((r) => r.idUsuario === u.idUsuario);
  const ids = new Set(tarjetas.map((t) => t.tarjetaID));
  const equipos = data.equipos.filter((e) => e.idUsuario === u.idUsuario);
  const permisos = data.permisos.filter((p) => p.idUsuario === u.idUsuario);
  const aCargo = inv.filter((h) => h.dentro === false && h.custodio?.usuario?.idUsuario === u.idUsuario);
  const accesos = accesosDe(data, (a) => a.tarjetaID != null && ids.has(a.tarjetaID)).slice(0, 8);

  return (
    <div className="min-w-0 space-y-6">
      <section className="overflow-hidden rounded-card border border-line bg-surface">
        {u.portada ? (
          // eslint-disable-next-line @next/next/no-img-element -- same-origin /api/fotos, like Avatar
          <img src={u.portada} alt="" className="aspect-[5/1] w-full border-b border-line object-cover" />
        ) : <div aria-hidden className="cuadricula h-24 border-b border-line" />}
        <div className="px-5 pb-5">
          <div className="flex flex-wrap items-end justify-between gap-3">
            <Avatar nombre={u.nombreDeUsuario} foto={u.fotoDePerfil} className="relative -mt-12 h-24 w-24 text-2xl ring-4 ring-surface" />
            {acciones}
          </div>
          <div className="mt-3 flex flex-wrap items-center gap-2">
            <h2 className="break-words text-2xl font-semibold tracking-tight">{u.nombreDeUsuario}</h2>
            {u.rol && <Badge>{u.rol === "admin" ? "Admin" : "Usuario"}</Badge>}
          </div>
          <p className="mt-2 text-sm text-ink-muted">
            Registrado {fmtDia(u.fechaDeCreacion)}
            {equipos.length > 0 && <> · Responsable de {equipos.map((e) => e.nombreDeEquipo).join(", ")}</>}
          </p>
        </div>
      </section>

      {/* prefixed: `children` may carry a key equal to the bare user id */}
      <Readme key={`readme-${u.idUsuario}`} idUsuario={u.idUsuario} editable={editable} />

      <Stats className="sm:grid-cols-3">
        <Stat label="Herramientas a cargo" value={aCargo.length} color="naranja" />
        <Stat color="azul" label="Cajas permitidas" value={permisos.filter((p) => p.tienePermiso).length} />
        <Stat color="verde" label="Tarjetas activas" value={tarjetas.filter((t) => t.estatus).length} />
      </Stats>

      {children}

      <Card title={`Herramientas a su cargo (${aCargo.length})`} flush>
        {aCargo.length === 0 ? <Empty>No tiene herramientas fuera de las cajas.</Empty> : (
          <ul className="divide-y divide-line">
            {aCargo.map((h) => (
              <li key={h.etiqueta.epc} className="flex items-center justify-between gap-3 px-5 py-3 text-sm">
                <Link href={`/herramientas?epc=${h.etiqueta.epc}`} className="font-medium text-brand-600 hover:underline">{h.objeto?.nombreDeObjeto}</Link>
                <span className="text-ink-muted">de <CajaLink id={h.cajaID} ix={ix} /> · {h.ultimo && hace(h.ultimo.fechaYHora)}</span>
              </li>
            ))}
          </ul>
        )}
      </Card>

      <div className="grid gap-6 md:grid-cols-2">
        <Card title="Tarjetas RFID" flush>
          {tarjetas.length === 0 ? <Empty>Sin tarjetas asignadas.</Empty> : (
            <ul className="divide-y divide-line">
              {tarjetas.map((t) => (
                <li key={t.tarjetaID} className="flex items-center justify-between px-5 py-3">
                  <span className="font-mono text-sm">{t.tarjetaID}</span>
                  <Estado activo={t.estatus} si="Activa" no="Inactiva" />
                </li>
              ))}
            </ul>
          )}
        </Card>
        <Card title="Permisos por caja" flush>
          {permisos.length === 0 ? <Empty>Sin permisos asignados.</Empty> : (
            <ul className="divide-y divide-line">
              {permisos.map((p) => (
                <li key={p.cajaID} className="flex items-center justify-between px-5 py-3 text-sm">
                  <CajaLink id={p.cajaID} ix={ix} />
                  <Badge tono={p.tienePermiso ? "ok" : "bad"}>{p.tienePermiso ? "Permitido" : "Revocado"}</Badge>
                </li>
              ))}
            </ul>
          )}
        </Card>
      </div>

      <Card title="Accesos recientes" flush>
        {accesos.length === 0 ? <Empty>Sin intentos de acceso.</Empty> : (
          <div className="overflow-x-auto">
            <table className="w-full">
              <thead className="bg-canvas"><tr><th className={th}>Fecha</th><th className={th}>Caja</th><th className={th}>Resultado</th><th className={th}>Motivo</th></tr></thead>
              <tbody className="divide-y divide-line">
                {accesos.map((a) => (
                  <tr key={a.accesoID}>
                    <td className={`${td} whitespace-nowrap text-ink-muted`}>{fmtFecha(a.fechaYHora)}</td>
                    <td className={td}><CajaLink id={a.cajaID} ix={ix} /></td>
                    <td className={td}><Badge tono={a.resultado === "autorizado" ? "ok" : "bad"}>{a.resultado === "autorizado" ? "Autorizado" : "Denegado"}</Badge></td>
                    <td className={`${td} text-ink-muted`}>{a.motivo ?? "—"}</td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
        )}
      </Card>
    </div>
  );
}
