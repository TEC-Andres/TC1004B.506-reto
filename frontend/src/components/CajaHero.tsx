"use client";
import { useEffect, type HTMLAttributes } from "react";

declare module "react" {
  // eslint-disable-next-line @typescript-eslint/no-namespace
  namespace JSX {
    interface IntrinsicElements {
      "model-viewer": HTMLAttributes<HTMLElement> & Record<string, unknown>;
    }
  }
}

export function CajaHero() {
  // model-viewer touches `window` on import, so load it only in the browser
  useEffect(() => { import("@google/model-viewer"); }, []);

  return (
    <a href="/finalPresentation.html" aria-label="Open the ToolNest presentation" className="block rounded-card focus-visible:outline-2 focus-visible:outline-brand-600">
      <model-viewer
        src="/toolnest-box.glb"
        alt="A 3D ToolNest toolbox"
        auto-rotate=""
        camera-orbit="-30deg 70deg auto"
        interaction-prompt="none"
        style={{ width: "100%", height: "min(440px, 90vw)", cursor: "pointer" }}
      />
    </a>
  );
}
