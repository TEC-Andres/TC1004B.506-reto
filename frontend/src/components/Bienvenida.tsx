/* eslint-disable @next/next/no-img-element -- static SVG, nothing to optimize */
import { CajaHero } from "./CajaHero";
import { Cinta } from "./Cinta";
import { Footer, permitirVideo, REPO, useVideoPermitido } from "./Footer";
import { Recorrido } from "./Recorrido";
import { Icon } from "./ui";

// Put the demo's Vimeo id here (the number in vimeo.com/<id>). Empty shows a placeholder.
const VIMEO_ID: string = "";

const PANEL = [
  ["home", "Overview", "Boxes, tools outside their box and the latest activity at a glance."],
  ["box", "Boxes", "Contents, access attempts, sensor readings and permissions for each box."],
  ["tool", "Tools", "A searchable catalog with the movement history of every item."],
  ["users", "Users", "RFID cards, box permissions and the tools each person is holding."],
  ["list", "Activity", "Accesses, inventory events and actuator events in one filterable feed."],
  ["chat", "AI assistant", "Ask a question about your boxes and keep a history of the answers."],
] as const;

const primario = "rounded-card bg-brand-600 px-6 py-3 text-sm font-semibold text-white hover:bg-brand-700";
const secundario = "rounded-card border border-line bg-canvas px-6 py-3 text-sm font-semibold hover:border-ink-faint";
// the framed content column: thin lines separate it from the white margins
const columna = "mx-auto max-w-6xl border-x border-line";
const titulo = "text-3xl font-medium tracking-tight sm:text-4xl";

// Landing page for visitors without a session.
export function Bienvenida({ onEntrar }: { onEntrar: () => void }) {
  const video = useVideoPermitido();

  return (
    <div lang="en" className="min-w-0 flex-1 bg-surface text-ink">
      <a href="#contenido" className="sr-only focus:not-sr-only focus:absolute focus:z-50 focus:bg-surface focus:p-3">Skip to content</a>
      <header className="sticky top-0 z-40 border-b border-line bg-surface">
        <div className="mx-auto flex h-16 max-w-6xl items-center gap-6 px-4 sm:px-6">
          <a href="#contenido" className="shrink-0">
            <img src="/toolnest.svg" alt="ToolNest" width={1530} height={704} className="h-16 w-auto" />
          </a>
          <nav aria-label="Main" className="hidden gap-1 text-sm font-medium md:flex">
            {[["Demo", "#demo"], ["How it works", "#how-it-works"], ["Dashboard", "#dashboard"], ["GitHub", REPO]].map(([texto, href]) => (
              <a key={href} href={href} className="rounded-card px-3 py-1.5 hover:bg-canvas">{texto}</a>
            ))}
          </nav>
          <button type="button" onClick={onEntrar} className="ml-auto rounded-card bg-ink px-4 py-1.5 text-sm font-semibold text-white hover:bg-black">Sign in</button>
        </div>
      </header>

      <main id="contenido">
        <section>
          <div className={`${columna} grid grid-cols-1 items-center gap-10 px-4 py-14 sm:px-10 lg:grid-cols-2 lg:py-20`}>
            <div className="text-center lg:text-left">
              <h1 className="text-4xl font-semibold tracking-tight sm:text-6xl">
                Every tool, <span className="text-brand-600">accounted for.</span>
              </h1>
              <p className="mx-auto mt-6 max-w-xl text-lg text-ink-muted lg:mx-0">
                ToolNest turns an ordinary toolbox into a connected one that knows what is inside, who opened it and what is still missing.
              </p>
              <div className="mt-8 flex flex-wrap justify-center gap-3 lg:justify-start">
                <button type="button" onClick={onEntrar} className={primario}>Sign in to your boxes</button>
                <a href="#demo" className={secundario}>Watch the demo</a>
              </div>
            </div>
            <CajaHero />
          </div>
        </section>

        {/* separates the hero from the first grid band */}
        <div aria-hidden className="flex h-1">
          {["bg-info", "bg-ok", "bg-brand-500", "bg-accent", "bg-brand-700", "bg-ink"].map((c) => <span key={c} className={`flex-1 ${c}`} />)}
        </div>

        <section id="how-it-works" className="scroll-mt-16 border-b border-line">
          <Recorrido>
            <h2 className={titulo}>How ToolNest works</h2>
            <p className="mx-auto mt-3 max-w-xl text-ink-muted">From tagging the first tool to knowing who has it.</p>
          </Recorrido>
        </section>

        <Cinta />

        <section id="demo" className="scroll-mt-16 border-b border-line">
          <div className={`${columna} px-4 py-20 sm:px-16`}>
            <h2 className={`${titulo} text-center`}>See it in action</h2>
            <div className="mt-10 flex aspect-video items-center justify-center overflow-hidden rounded-xl border border-line bg-canvas">
              {!VIMEO_ID ? (
                <p className="p-6 text-center text-ink-muted">The demo video is coming soon.</p>
              ) : video ? (
                <iframe
                  src={`https://player.vimeo.com/video/${VIMEO_ID}?dnt=1`}
                  title="ToolNest demo video"
                  allow="fullscreen; picture-in-picture"
                  loading="lazy"
                  className="h-full w-full"
                />
              ) : (
                <button type="button" onClick={() => permitirVideo(true)} className={secundario}>Load the video from Vimeo</button>
              )}
            </div>
          </div>
        </section>

        <section id="dashboard" className="scroll-mt-16 border-b border-line">
          <div className="border-b border-line px-4 py-16 text-center">
            <h2 className={titulo}>One dashboard for the whole workshop</h2>
          </div>
          <ul className={`${columna} grid gap-px bg-line sm:grid-cols-2 lg:grid-cols-3`}>
            {/* the 1px gap over a line-coloured background draws the shared borders */}
            {PANEL.map(([icono, nombre, texto]) => (
              <li key={nombre} className="bg-surface p-8">
                <Icon name={icono} className="h-5 w-5 text-brand-600" />
                <h3 className="mt-5 text-lg font-medium">{nombre}</h3>
                <p className="mt-1 text-ink-muted">{texto}</p>
              </li>
            ))}
          </ul>
        </section>

        <section className="border-b border-line">
          <div className={`${columna} grid md:grid-cols-2`}>
            <h2 className={`${titulo} border-b border-line p-10 md:border-b-0 md:border-r md:p-14`}>Stop searching.<br />Start working.</h2>
            <div className="p-10 md:p-14">
              <p className="text-lg text-ink-muted">Open the dashboard, or read the code behind the box.</p>
              <div className="mt-8 flex flex-wrap gap-3">
                <button type="button" onClick={onEntrar} className={primario}>Sign in</button>
                <a href={REPO} className={secundario}>View on GitHub</a>
              </div>
            </div>
          </div>
        </section>
      </main>
      <div className="mt-20"><Footer /></div>
    </div>
  );
}
