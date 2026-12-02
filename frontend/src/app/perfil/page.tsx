"use client";

import { useState } from "react";
import { CambiarContrasena } from "@/components/CambiarContrasena";
import { CambiarFoto } from "@/components/CambiarFoto";
import { useData } from "@/components/DataProvider";
import { PerfilUsuario } from "@/components/PerfilUsuario";
import { Card, Empty, PageHeader } from "@/components/ui";
import { cerrarSesion } from "@/lib/api";

const boton = "h-10 rounded-card border border-line bg-canvas px-4 text-sm font-semibold hover:border-ink-faint";

export default function Perfil() {
  const { data, sesion, refresh } = useData();
  const [dialogo, setDialogo] = useState<"foto" | "portada" | "contrasena" | null>(null);
  const yo = data.usuarios.find((u) => String(u.idUsuario) === sesion?.idUsuario);

  async function salir() {
    await cerrarSesion();
    refresh();
  }

  // an account without a user row has no photo or password of its own to change
  const acciones = sesion && (
    <div className="flex flex-wrap gap-2">
      {sesion.idUsuario && (
        <>
          <button type="button" onClick={() => setDialogo("foto")} className={boton}>Cambiar foto</button>
          <button type="button" onClick={() => setDialogo("portada")} className={boton}>Cambiar portada</button>
          <button type="button" onClick={() => setDialogo("contrasena")} className={boton}>Cambiar contraseña</button>
        </>
      )}
      <button type="button" onClick={salir} className={boton}>Cerrar sesión</button>
    </div>
  );

  return (
    <div className="mx-auto max-w-4xl">
      <PageHeader title="Mi perfil" subtitle="Tu cuenta, tus tarjetas, tus permisos y las herramientas a tu cargo." />
      {dialogo === "contrasena" && <CambiarContrasena onClose={() => setDialogo(null)} />}
      {dialogo === "foto" && <CambiarFoto onClose={() => setDialogo(null)} onSaved={refresh} />}
      {dialogo === "portada" && <CambiarFoto portada onClose={() => setDialogo(null)} onSaved={refresh} />}
      {sesion && yo ? (
        <PerfilUsuario u={{ ...yo, fotoDePerfil: sesion.foto, rol: sesion.rol }} acciones={acciones} editable />
      ) : (
        <Card>
          <Empty>{sesion ? `${sesion.nombre} no tiene un registro de usuario.` : "No hay una sesión iniciada."}</Empty>
          <div className="flex justify-center">{acciones}</div>
        </Card>
      )}
    </div>
  );
}
