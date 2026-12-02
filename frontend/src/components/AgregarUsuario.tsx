"use client";

import { useEffect, useRef, useState } from "react";
import { accesosRecientes, crearUsuario } from "@/lib/api";
import { reducir, TIPOS } from "@/lib/foto";
import type { Rol, Usuario } from "@/lib/types";
import { useData } from "./DataProvider";

const SONDEO_MS = 2000;
// Waits for a card tapped on any box reader after this dialog opened.
// The master stores every read in Accesos (about every 3 s). No clocks are compared: a new row is a new tap.
function useTarjetaLeida() {
  const [tarjeta, setTarjeta] = useState<string | null>(null);
  const [error, setError] = useState(false);

  useEffect(() => {
    let vistos: Set<number> | null = null;
    let activo = true;
    let timer: ReturnType<typeof setTimeout>;
    async function sondear() {
      try {
        const filas = await accesosRecientes();
        if (!activo) return;
        // newest first; only HF reads are user cards (UHF reads are tool tags)
        const nueva = vistos && filas.find((a) => !vistos!.has(a.accesoID) && a.motivo?.startsWith("HF:"));
        vistos = new Set(filas.map((a) => a.accesoID));
        if (nueva) setTarjeta(nueva.codigoLeido);
        setError(false);
      } catch {
        if (activo) setError(true);
      }
      if (activo) timer = setTimeout(sondear, SONDEO_MS);
    }
    sondear();
    return () => { activo = false; clearTimeout(timer); };
  }, []);

  return { tarjeta, error };
}

const campo = "mt-1 w-full rounded-card border border-line bg-surface px-3 py-2 text-sm outline-none focus:border-brand-500 focus:ring-2 focus:ring-brand-100";

export function AgregarUsuario({ onClose, onCreated }: { onClose: () => void; onCreated: (id: Usuario["idUsuario"]) => void }) {
  const { data, ix } = useData();
  const dialog = useRef<HTMLDialogElement>(null);
  const { tarjeta, error: sinLector } = useTarjetaLeida();
  const [nombre, setNombre] = useState("");
  const [equipoID, setEquipoID] = useState(data.equipos.length === 1 ? String(data.equipos[0].equipoID) : "");
  const [rol, setRol] = useState<Rol>("usuario");
  const [contrasena, setContrasena] = useState("");
  const [foto, setFoto] = useState<string | null>(null);
  const [error, setError] = useState<string | null>(null);
  const [guardando, setGuardando] = useState(false);

  useEffect(() => dialog.current?.showModal(), []);

  const registrada = tarjeta ? data.rfid.find((r) => r.tarjetaID.toUpperCase() === tarjeta.toUpperCase()) : undefined;
  const listo = Boolean(tarjeta && !registrada && nombre.trim() && equipoID && foto && !(rol === "admin" && !contrasena) && !guardando);

  async function elegirFoto(archivo?: File) {
    setFoto(null);
    setError(null);
    if (!archivo) return;
    if (!TIPOS.includes(archivo.type)) return setError("Solo se aceptan imágenes JPG, PNG o WEBP.");
    try {
      setFoto(await reducir(archivo));
    } catch {
      setError("No se pudo leer esa imagen.");
    }
  }

  async function guardar(e: React.FormEvent) {
    e.preventDefault();
    if (!listo || !tarjeta || !foto) return;
    setGuardando(true);
    setError(null);
    try {
      const { idUsuario } = await crearUsuario({ nombre: nombre.trim(), tarjetaID: tarjeta, equipoID, rol, contrasena, foto });
      onCreated(idUsuario);
      dialog.current?.close();
    } catch (err) {
      setError(err instanceof Error ? err.message : String(err));
      setGuardando(false);
    }
  }

  return (
    <dialog ref={dialog} onClose={onClose} aria-labelledby="agregar-titulo" className="m-auto w-[min(28rem,calc(100vw-2rem))] rounded-card border border-line bg-surface p-5 text-ink shadow-card backdrop:bg-black/40">
      <form onSubmit={guardar} className="space-y-4">
        <h2 id="agregar-titulo" className="text-lg font-semibold">Agregar usuario</h2>

        <div role="status" className="rounded-card bg-canvas px-4 py-3 text-sm">
          {!tarjeta ? "Acerca la tarjeta al lector de la caja. Puede tardar unos segundos en aparecer." : (
            <>
              Tarjeta leída: <span className="font-mono font-semibold">{tarjeta}</span>
              {registrada && (
                <p className="mt-1 text-bad">
                  Ya pertenece a {ix.usuario.get(registrada.idUsuario)?.nombreDeUsuario ?? "otro usuario"}. Acerca otra tarjeta.
                </p>
              )}
            </>
          )}
          {sinLector && <p className="mt-1 text-bad">No se pueden consultar las lecturas. Reintentando…</p>}
        </div>

        <label className="block text-sm font-medium">
          Nombre
          <input value={nombre} onChange={(e) => setNombre(e.target.value)} maxLength={30} required className={campo} />
        </label>

        <label className="block text-sm font-medium">
          Equipo
          <select value={equipoID} onChange={(e) => setEquipoID(e.target.value)} required className={campo}>
            <option value="" disabled>Selecciona un equipo</option>
            {data.equipos.map((q) => <option key={q.equipoID} value={q.equipoID}>{q.nombreDeEquipo}</option>)}
          </select>
          <span className="mt-1 block text-xs font-normal text-ink-muted">Solo podrá abrir las cajas de este equipo.</span>
        </label>

        <label className="block text-sm font-medium">
          Rol
          <select value={rol} onChange={(e) => setRol(e.target.value as Rol)} className={campo}>
            <option value="usuario">Usuario (solo consulta)</option>
            <option value="admin">Admin</option>
          </select>
        </label>

        <label className="block text-sm font-medium">
          Contraseña {rol === "usuario" && <span className="font-normal text-ink-muted">(opcional; sin ella no puede entrar a esta página)</span>}
          <input type="password" value={contrasena} onChange={(e) => setContrasena(e.target.value)} minLength={8} maxLength={128} required={rol === "admin"} autoComplete="new-password" className={campo} />
        </label>

        <label className="block text-sm font-medium">
          Foto de perfil
          <input type="file" accept={TIPOS.join(",")} required onChange={(e) => elegirFoto(e.target.files?.[0])} className={campo} />
        </label>
        {foto && (
          // eslint-disable-next-line @next/next/no-img-element -- local data URL preview
          <img src={foto} alt="Vista previa de la foto" className="h-20 w-20 rounded-full object-cover" />
        )}

        {error && <p role="alert" className="text-sm text-bad">{error}</p>}

        <div className="flex justify-end gap-2">
          <button type="button" onClick={() => dialog.current?.close()} className="h-10 rounded-card border border-line px-4 text-sm font-medium hover:bg-canvas">
            Cancelar
          </button>
          <button type="submit" disabled={!listo} className="h-10 rounded-card bg-brand-600 px-4 text-sm font-semibold text-white hover:bg-brand-700 disabled:cursor-not-allowed disabled:opacity-50">
            {guardando ? "Guardando…" : "Guardar"}
          </button>
        </div>
      </form>
    </dialog>
  );
}
