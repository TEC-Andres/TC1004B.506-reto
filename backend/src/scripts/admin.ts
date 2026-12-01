// Creates an admin, or makes an existing user admin and sets their password:
//   npm run admin -- "Nombre Apellido"
import { createInterface } from "node:readline/promises";
import { Writable } from "node:stream";
import dotenv from "dotenv";
import { guardarAdmin } from "../lib/toolnest.js";

dotenv.config();

const nombre = process.argv.slice(2).join(" ").trim();
if (!nombre || [...nombre].length > 30) {
  console.error('Uso: npm run admin -- "Nombre" (máximo 30 caracteres)');
  process.exit(1);
}

async function main() {
  let oculto = false;
  const salida = new Writable({
    write(trozo, _cod, listo) {
      if (!oculto) process.stdout.write(trozo);
      listo();
    },
  });
  const rl = createInterface({ input: process.stdin, output: salida, terminal: true });
  const respuesta = rl.question(`Contraseña para ${nombre} (mínimo 8, no se muestra): `);
  oculto = true;
  const contrasena = await respuesta;
  rl.close();
  console.log();

  if (contrasena.length < 8 || contrasena.length > 128) {
    console.error("La contraseña debe tener entre 8 y 128 caracteres.");
    process.exit(1);
  }
  console.log(await guardarAdmin(nombre, contrasena));
  process.exit(0);
}

main().catch((e) => {
  console.error(e instanceof Error ? e.message : e);
  process.exit(1);
});
