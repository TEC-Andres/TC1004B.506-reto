"use client";

import { useMemo, useState } from "react";
import { useData } from "@/components/DataProvider";
import { BusquedaFiltros, CHIPS_ACTIVIDAD, filtrosActividad } from "@/components/BusquedaActividad";
import { ActividadList } from "@/components/domain";
import { Card, PageHeader } from "@/components/ui";
import { actividad, filtrarActividad } from "@/lib/derive";

const PAGINA = 50;

export default function Actividad() {
  const { data, ix } = useData();
  const feed = useMemo(() => actividad(data, ix), [data, ix]);
  const [q, setQ] = useState("");
  const [n, setN] = useState(PAGINA);

  const rows = useMemo(() => filtrarActividad(feed, q, ix), [feed, q, ix]);
  const filtros = useMemo(() => filtrosActividad(feed, data), [feed, data]);

  return (
    <>
      <PageHeader title="Actividad" subtitle="Accesos, movimientos de inventario, acciones de actuadores e historial de cambios." />
      <BusquedaFiltros value={q} onChange={setQ} filtros={filtros} chips={CHIPS_ACTIVIDAD} label="Buscar en actividad"
        placeholder='Buscar… type:access rfid:E200 author:"María"' />
      <Card flush title={`${rows.length} eventos`}>
        <ActividadList items={rows.slice(0, n)} ix={ix} />
        {rows.length > n && (
          <div className="border-t border-line p-3 text-center">
            <button onClick={() => setN(n + PAGINA)} className="text-sm font-medium text-brand-600 hover:underline">Mostrar más</button>
          </div>
        )}
      </Card>
    </>
  );
}
