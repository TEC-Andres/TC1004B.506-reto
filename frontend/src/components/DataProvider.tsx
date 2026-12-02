"use client";

import { createContext, useCallback, useContext, useEffect, useMemo, useRef, useState } from "react";
import { usePathname, useRouter } from "next/navigation";
import { leerPulso, leerSesion, loadAll, SinSesion, type Source } from "@/lib/api";
import { indexes, inventario, type EstadoHerramienta, type Ix } from "@/lib/derive";
import type { Data, Sesion } from "@/lib/types";
import { Bienvenida } from "./Bienvenida";

const REFRESH_MS = 30_000; // fallback: the pulse below triggers reloads as soon as the DB changes
const PULSO_MS = 1_000;
const HABIA_SESION = "toolnest-habia-sesion"; // hint only; the server cookie stays the authority

type Ctx = {
  data: Data;
  ix: Ix;
  inv: EstadoHerramienta[];
  source: Source;
  sesion: Sesion | null;
  error?: string;
  updatedAt: number;
  refreshing: boolean;
  refresh: () => void;
  enLinea: Record<string, boolean>; // cajaID -> box is on (DB clock, backend /pulso)
};

const DataContext = createContext<Ctx | null>(null);

export function useData() {
  const ctx = useContext(DataContext);
  if (!ctx) throw new Error("useData must be used inside <DataProvider>");
  return ctx;
}

// shortcut: loads every table on each refresh; fine for a few boxes, add per-page endpoints if tables grow large.
export function DataProvider({ children }: { children: React.ReactNode }) {
  const [state, setState] = useState<{ data: Data; sesion: Sesion | null; source: Source; error?: string; updatedAt: number } | null>(null);
  const [refreshing, setRefreshing] = useState(false);
  const [sinSesion, setSinSesion] = useState<boolean | null>(null); // null: not checked yet
  const router = useRouter();
  const pathname = usePathname();
  const ultima = useRef(0);
  const [enLinea, setEnLinea] = useState<Record<string, boolean>>({});

  const refresh = useCallback(async () => {
    const mia = ++ultima.current;
    setRefreshing(true);
    try {
      // A browser that had a session gets one silent retry before the landing page:
      // a stray 401 on reload must not flash it. shortcut: one retry, no backoff.
      for (let reintento = Boolean(localStorage.getItem(HABIA_SESION)); ; reintento = false) {
        try {
          // who is asking comes first: no session, no data requests
          const sesion = await leerSesion();
          if (mia !== ultima.current) return; // a newer refresh (e.g. right after login) owns the state
          setSinSesion(false);
          const r = await loadAll();
          if (mia !== ultima.current) return;
          localStorage.setItem(HABIA_SESION, "1");
          setState({ ...r, sesion, updatedAt: Date.now() });
          return;
        } catch (e) {
          if (!(e instanceof SinSesion)) throw e;
          if (mia !== ultima.current) return; // stale 401 from before the login must not bring the landing back
          if (reintento) continue;
          localStorage.removeItem(HABIA_SESION);
          setState(null); // drop the data once the session ends
          setSinSesion(true);
          return;
        }
      }
    } finally {
      setRefreshing(false);
    }
  }, []);

  useEffect(() => {
    // eslint-disable-next-line react-hooks/set-state-in-effect -- initial fetch
    refresh();
    const id = setInterval(refresh, REFRESH_MS);
    return () => clearInterval(id);
  }, [refresh]);

  // One cheap query a second; the 16 tables reload only when a device wrote something new.
  const conDatos = Boolean(state);
  useEffect(() => {
    if (!conDatos) return;
    let visto: string | null = null;
    let enCurso = false;
    const id = setInterval(async () => {
      if (enCurso) return;
      enCurso = true;
      try {
        const p = await leerPulso();
        setEnLinea((prev) => (JSON.stringify(prev) === JSON.stringify(p.enLinea) ? prev : p.enLinea));
        if (visto !== null && p.ultimo !== visto) refresh();
        visto = p.ultimo;
      } catch {
        // demo mode or backend down: the 30 s refresh still runs
      } finally {
        enCurso = false;
      }
    }, PULSO_MS);
    return () => clearInterval(id);
  }, [conDatos, refresh]);

  const value = useMemo(() => {
    if (!state) return null;
    const ix = indexes(state.data);
    return { ...state, ix, inv: inventario(state.data, ix), refreshing, refresh, enLinea };
  }, [state, refreshing, refresh, enLinea]);

  const enLanding = pathname === "/";
  useEffect(() => {
    if (sinSesion && !enLanding) router.replace("/auth");
  }, [sinSesion, enLanding, router]);

  // only on a confirmed missing session: while still checking, a signed-in user must not see the landing page
  if (sinSesion) {
    return enLanding ? <Bienvenida onEntrar={() => router.push("/auth")} /> : null;
  }
  if (!value) {
    return (
      <div className="flex flex-1 items-center justify-center p-12 text-ink-muted" role="status">
        Cargando datos de ToolNest…
      </div>
    );
  }
  return <DataContext.Provider value={value}>{children}</DataContext.Provider>;
}
