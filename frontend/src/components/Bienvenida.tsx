// Landing page for visitors without a session. Template: style it here.
export function Bienvenida({ onEntrar }: { onEntrar: () => void }) {
  return (
    <main className="flex flex-1 flex-col items-center justify-center gap-4 p-6 text-center">
      <h1 className="text-3xl font-bold">ToolNest</h1>
      <p className="max-w-md text-ink-muted">
        Sistema inteligente para guardar y gestionar herramientas.
      </p>
      <button type="button" onClick={onEntrar} className="h-10 rounded-card bg-brand-600 px-6 text-sm font-semibold text-white hover:bg-brand-700">
        Iniciar sesión
      </button>
    </main>
  );
}
