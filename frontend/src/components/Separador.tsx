"use client";

import { layoutWithLines, prepareWithSegments } from "@chenglou/pretext";
import { useEffect, useRef } from "react";
import { encender, enfriar, type Rastro } from "@/lib/rastro";

const ANCHO = 48;
const ALTO = 23;
const FILAS = 7;
// The words hidden in the strip. Pretext wraps them to its width, one character per cell.
const TEXTO = "tag · open · take · return · track · RFID · toolbox · inventory · access · alarm · ToolNest · ".repeat(12);
const FUENTE = "11px Consolas, monospace";
const COLORES = ["#ffe3cc", "#f9b90a", "#e65100", "#e3f5ea", "#e3effc", "#ffd8a8"]; // soft tints of the tokens
const GRIS = "#f4f5f7"; // canvas

// A stable pseudo-random number per cell, so the pattern doesn't change between frames.
function azar(col: number, fila: number) {
  const n = Math.imul(col, 374761393) + Math.imul(fila, 668265263);
  const m = Math.imul(n ^ (n >>> 13), 1274126177);
  return (m ^ (m >>> 16)) >>> 0;
}

// Pixel strip between two sections: faint grey cells, and a coloured trail behind the cursor.
export function Separador() {
  const lienzo = useRef<HTMLCanvasElement>(null);

  useEffect(() => {
    const canvas = lienzo.current;
    const ctx = canvas?.getContext("2d");
    if (!canvas || !ctx) return;

    const quieto = window.matchMedia("(prefers-reduced-motion: reduce)").matches;
    const rastro: Rastro = new Map();
    let lineas: string[] = [];
    let cuadro = 0;
    let antes = 0;

    function pintar(ahora: number) {
      enfriar(rastro, Math.max(0, Math.min(ahora - antes, 50)));
      antes = ahora;
      const ancho = canvas!.clientWidth;
      ctx!.clearRect(0, 0, ancho, FILAS * ALTO);
      for (let fila = 0; fila < FILAS; fila++) {
        for (let col = 0; col * ANCHO < ancho; col++) {
          const n = azar(col + 1, fila + 1);
          const calor = rastro.get(`${col},${fila}`) ?? 0;
          if (n % 4 === 0) {
            ctx!.globalAlpha = 1;
            ctx!.fillStyle = GRIS;
            ctx!.fillRect(col * ANCHO, fila * ALTO, ANCHO, ALTO);
          }
          if (!calor) continue;
          ctx!.globalAlpha = Math.min(1, calor * 1.5);
          if (n % 3 === 0) {
            ctx!.fillStyle = COLORES[n % COLORES.length];
            ctx!.fillRect(col * ANCHO, fila * ALTO, ANCHO, ALTO);
          } else if (n % 3 === 1) {
            ctx!.fillStyle = "#7b8794"; // ink-faint
            ctx!.fillText(lineas[fila]?.[col]?.trim() ?? "", col * ANCHO + ANCHO / 2, fila * ALTO + ALTO / 2);
          }
        }
      }
      cuadro = rastro.size ? requestAnimationFrame(pintar) : 0;
    }

    function medir() {
      const escala = window.devicePixelRatio || 1;
      const ancho = canvas!.clientWidth;
      canvas!.width = ancho * escala;
      canvas!.height = FILAS * ALTO * escala;
      ctx!.setTransform(escala, 0, 0, escala, 0, 0);
      ctx!.font = FUENTE;
      ctx!.textAlign = "center";
      ctx!.textBaseline = "middle";
      const espacio = ANCHO - ctx!.measureText("M").width;
      const preparado = prepareWithSegments(TEXTO, FUENTE, { letterSpacing: espacio, whiteSpace: "pre-wrap" });
      lineas = layoutWithLines(preparado, Math.ceil(ancho / ANCHO) * ANCHO, ALTO).lines.map((l) => l.text);
      pintar(antes);
    }

    function mover(e: PointerEvent) {
      encender(rastro, e.offsetX / ANCHO, e.offsetY / ALTO);
      if (cuadro) return;
      antes = performance.now();
      cuadro = requestAnimationFrame(pintar);
    }

    const observador = new ResizeObserver(() => {
      cancelAnimationFrame(cuadro);
      cuadro = 0;
      medir();
    });
    observador.observe(canvas);
    if (!quieto) canvas.addEventListener("pointermove", mover, { passive: true });
    return () => {
      observador.disconnect();
      cancelAnimationFrame(cuadro);
      canvas.removeEventListener("pointermove", mover);
    };
  }, []);

  return <canvas ref={lienzo} aria-hidden className="block w-full" style={{ height: FILAS * ALTO }} />;
}
