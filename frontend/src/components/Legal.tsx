/* eslint-disable @next/next/no-img-element -- static SVG, nothing to optimize */
import Link from "next/link";
import { Footer } from "./Footer";

// Frame shared by the public text pages (terms, privacy).
export function Legal({ title, sections }: { title: string; sections: [string, string][] }) {
  return (
    <div lang="en" className="flex min-h-screen flex-col bg-surface text-ink">
      <header className="border-b border-line">
        <div className="mx-auto flex h-16 max-w-6xl items-center px-4 sm:px-6">
          <Link href="/" className="shrink-0">
            <img src="/toolnest.svg" alt="ToolNest" width={1530} height={704} className="h-16 w-auto" />
          </Link>
        </div>
      </header>
      <main className="mx-auto w-full max-w-3xl flex-1 px-4 py-12 sm:px-6">
        <h1 className="text-3xl font-bold">{title}</h1>
        {sections.map(([heading, body]) => (
          <section key={heading} className="mt-8">
            <h2 className="text-lg font-semibold">{heading}</h2>
            <p className="mt-2 text-ink-muted">{body}</p>
          </section>
        ))}
      </main>
      <Footer />
    </div>
  );
}
