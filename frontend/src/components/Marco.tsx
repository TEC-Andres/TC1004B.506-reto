import { Rejilla } from "./Rejilla";

// Corner marks copied from github.com: each cell keeps its colour, only the fade moves.
// Listed in the order they light up: the left corner runs clockwise, the right one counterclockwise.
const ARRIBA_IZQ = "col-start-1 row-start-1";
const ARRIBA_DER = "col-start-2 row-start-1";
const ABAJO_IZQ = "col-start-1 row-start-2";
const ABAJO_DER = "col-start-2 row-start-2";
const ESQUINAS = [
  ["left-5", `${ARRIBA_IZQ} bg-[#23ea57]`, `${ARRIBA_DER} bg-[#08872b]`, `${ABAJO_DER} bg-[#9f51fa]`, `${ABAJO_IZQ} bg-[#3094ff]`],
  ["right-5", `${ARRIBA_IZQ} bg-[#da7210]`, `${ABAJO_IZQ} bg-[#08872b]`, `${ABAJO_DER} bg-[#0377ff]`, `${ARRIBA_DER} bg-[#db9d00]`],
];
const PASO_S = 0.35;

// Grid-paper band used as a separator: fades in from the top, with pixel marks in its corners.
export function Marco({ children, quieto }: { children: React.ReactNode; quieto: boolean }) {
  return (
    <div className="cuadricula relative isolate overflow-hidden">
      <div aria-hidden className="absolute inset-x-0 top-0 -z-10 h-32 bg-linear-to-b from-canvas to-transparent" />
      <Rejilla />
      {ESQUINAS.map(([lado, ...celdas]) => (
        <span key={lado} aria-hidden className={`absolute top-5 grid grid-cols-2 ${lado}`}>
          {celdas.map((c, i) => (
            <span
              key={c}
              style={{ animationDelay: `${(i - 4) * PASO_S}s`, animationPlayState: quieto ? "paused" : "running" }}
              className={`h-2.5 w-2.5 motion-safe:animate-[persecucion_1.4s_linear_infinite] ${c}`}
            />
          ))}
        </span>
      ))}
      {children}
    </div>
  );
}
