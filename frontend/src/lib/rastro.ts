// Heat of the grid cells lit by the cursor: "col,row" -> 0..1.
export type Rastro = Map<string, number>;

export const CELDA = 12; // px, same as .cuadricula in globals.css
const RADIO = 2.5; // cells
const VIDA_MS = 600;

// Lights the cells around a point; the closer to it, the hotter.
export function encender(rastro: Rastro, x: number, y: number) {
  const cx = Math.floor(x / CELDA);
  const cy = Math.floor(y / CELDA);
  const r = Math.floor(RADIO);
  for (let col = cx - r; col <= cx + r; col++) {
    for (let fila = cy - r; fila <= cy + r; fila++) {
      const calor = 1 - Math.hypot(col - cx, fila - cy) / RADIO;
      const llave = `${col},${fila}`;
      if (calor > (rastro.get(llave) ?? 0)) rastro.set(llave, calor);
    }
  }
}

export function enfriar(rastro: Rastro, ms: number) {
  for (const [llave, calor] of rastro) {
    const queda = calor - ms / VIDA_MS;
    if (queda > 0) rastro.set(llave, queda);
    else rastro.delete(llave);
  }
}
