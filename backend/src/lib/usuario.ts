// Validation for POST /usuarios, kept free of database imports so it can be tested alone.
import { contrasenaValida, REGLA_CONTRASENA, ROLES, type Rol } from "./auth.js";
import type { Extension } from "./fotos.js";

const MAXIMO_BYTES = 700 * 1024; // the frontend sends 256x256 pictures, far below this

// The type comes from the file's own bytes, never from what the client says it is.
function tipoDe(b: Buffer): Extension | null {
  if (b[0] === 0xff && b[1] === 0xd8 && b[2] === 0xff) return "jpg";
  if (b.subarray(0, 8).equals(Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]))) return "png";
  if (b.toString("latin1", 0, 4) === "RIFF" && b.toString("latin1", 8, 12) === "WEBP") return "webp";
  return null;
}

// A data URL from the browser -> the picture's bytes, or null if it isn't acceptable.
export function leerImagen(foto: unknown) {
  const base64 = typeof foto === "string" ? /^data:image\/(?:jpeg|png|webp);base64,(.*)$/.exec(foto)?.[1] : undefined;
  const bytes = Buffer.from(base64 ?? "", "base64");
  const ext = tipoDe(bytes);
  return ext && bytes.length <= MAXIMO_BYTES ? { bytes, ext } : null;
}
export const REGLA_FOTO = "La foto debe ser JPG, PNG o WEBP de menos de 700 KB.";

export function validarUsuario(body: unknown) {
  const { nombre, tarjetaID, equipoID, rol, contrasena, foto } = (body ?? {}) as Record<string, unknown>;
  const limpio = typeof nombre === "string" ? nombre.trim() : "";
  // [...] counts characters like MySQL's VARCHAR(30), not UTF-16 units
  if (!limpio || [...limpio].length > 30) return { error: "El nombre debe tener entre 1 y 30 caracteres." };
  // 8 hex digits = HF card UID, 24 = UHF EPC: the only IDs a box can match
  if (typeof tarjetaID !== "string" || !/^([0-9A-Fa-f]{8}|[0-9A-Fa-f]{24})$/.test(tarjetaID)) return { error: "Tarjeta RFID inválida." };
  if (typeof equipoID !== "string" || !/^[0-9a-fA-F-]{36}$/.test(equipoID)) return { error: "Selecciona un equipo." };
  if (!ROLES.includes(rol as Rol)) return { error: "Selecciona un rol." };
  // optional for "usuario" (they can sign in with their card); an admin can only act with a password
  const clave = contrasena === undefined || contrasena === "" ? undefined : contrasena;
  if (clave === undefined ? rol === "admin" : !contrasenaValida(clave)) {
    return { error: `${REGLA_CONTRASENA} Es obligatoria para admin.` };
  }
  const imagen = leerImagen(foto);
  if (!imagen) return { error: REGLA_FOTO };
  return { nombre: limpio, tarjetaID: tarjetaID.toUpperCase(), equipoID, rol: rol as Rol, contrasena: clave as string | undefined, foto: imagen };
}
