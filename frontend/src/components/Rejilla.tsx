"use client";

import { layoutWithLines, prepareWithSegments } from "@chenglou/pretext";
import { useEffect, useRef } from "react";
import { CELDA, encender, enfriar, type Rastro } from "@/lib/rastro";

// The words hidden under the grid. Pretext wraps them to the window, one character per cell.
const TEXTO = "tag · open · take · return · track · RFID · toolbox · torque wrench · multimeter · cordless drill · inventory · access · alarm · ToolNest · ".repeat(60);
const FUENTE = "10px Consolas, monospace";
const COLORES = ["#e65100", "#f9b90a", "#1d5fa8"]; // brand, accent, info
const FUERZA = 0.3; // opacity of the hottest cell

// Faint cursor trail for a grid band: fills its parent, behind the content.
export function Rejilla() {
  const lienzo = useRef<HTMLCanvasElement>(null);

  useEffect(() => {
    const canvas = lienzo.current;
    const ctx = canvas?.getContext("2d");
    if (!canvas || !ctx || window.matchMedia("(prefers-reduced-motion: reduce)").matches) return;

    const rastro: Rastro = new Map();
    let lineas: string[] = [];
    let cuadro = 0;
    let antes = 0;

    function medir() {
      const escala = window.devicePixelRatio || 1;
      const ancho = canvas!.clientWidth;
      canvas!.width = ancho * escala;
      canvas!.height = canvas!.clientHeight * escala;
      ctx!.setTransform(escala, 0, 0, escala, 0, 0);
      ctx!.font = FUENTE;
      ctx!.textAlign = "center";
      ctx!.textBaseline = "middle";
      const espacio = CELDA - ctx!.measureText("M").width;
      const preparado = prepareWithSegments(TEXTO, FUENTE, { letterSpacing: espacio, whiteSpace: "pre-wrap" });
      lineas = layoutWithLines(preparado, Math.ceil(ancho / CELDA) * CELDA, CELDA).lines.map((l) => l.text);
    }

    function pintar(ahora: number) {
      enfriar(rastro, Math.min(ahora - antes, 50));
      antes = ahora;
      ctx!.clearRect(0, 0, canvas!.width, canvas!.height);
      for (const [llave, calor] of rastro) {
        const [col, fila] = llave.split(",").map(Number);
        const azar = Math.abs((col * 73856093) ^ (fila * 19349663));
        const letra = lineas[fila % lineas.length]?.[col]?.trim();
        ctx!.globalAlpha = calor * FUERZA;
        // a few coloured squares, a few letters, the rest stays empty
        if (azar % 7 === 0) {
          ctx!.fillStyle = COLORES[azar % COLORES.length];
          ctx!.fillRect(col * CELDA + 1, fila * CELDA + 1, CELDA - 1, CELDA - 1);
        } else if (azar % 3 === 0 && letra) {
          ctx!.fillStyle = "#1f2933";
          ctx!.fillText(letra, col * CELDA + CELDA / 2, fila * CELDA + CELDA / 2);
        }
      }
      cuadro = rastro.size ? requestAnimationFrame(pintar) : 0;
    }

    function animar() {
      if (cuadro) return;
      antes = performance.now();
      cuadro = requestAnimationFrame(pintar);
    }

    function mover(e: PointerEvent) {
      const caja = canvas!.getBoundingClientRect();
      encender(rastro, e.clientX - caja.left, e.clientY - caja.top);
      animar();
    }

    const banda = canvas.parentElement!;
    const tamano = new ResizeObserver(medir);
    tamano.observe(canvas);
    banda.addEventListener("pointermove", mover, { passive: true });
    return () => {
      cancelAnimationFrame(cuadro);
      tamano.disconnect();
      banda.removeEventListener("pointermove", mover);
    };
  }, []);

  return <canvas ref={lienzo} aria-hidden className="pointer-events-none absolute inset-0 -z-10 h-full w-full" />;
}
