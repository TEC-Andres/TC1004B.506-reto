/* eslint-disable @next/next/no-img-element -- static SVGs, nothing to optimize */
import s from "./CajaHero.module.css";

export function CajaHero() {
  return (
    <div>
      <div className={s.escena} role="img" aria-label="A 3D ToolNest toolbox opening, with tagged tools rising out of it">
        <div className={s.caja}>
          <div className={`${s.cara} ${s.fondo}`} />
          <div className={`${s.cara} ${s.atras}`} />
          <div className={`${s.cara} ${s.lado} ${s.izquierda}`}><img src="/favicon.svg" alt="" /></div>
          <div className={`${s.cara} ${s.lado} ${s.derecha}`}><img src="/favicon.svg" alt="" /></div>
          <div className={`${s.cara} ${s.frente}`}><img src="/toolnest-contour.svg" alt="" /></div>
          <div className={s.tapa}><img src="/favicon.svg" alt="" /></div>
          {[1, 2, 3].map((n) => <img key={n} src="/favicon.svg" alt="" className={s.etiqueta} />)}
        </div>
      </div>
    </div>
  );
}
