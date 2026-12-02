// Profile pictures and READMEs live in an S3 compatible bucket (Cloudflare R2), so every backend sees them.
// S3_ENDPOINT includes the bucket: https://<account>.r2.cloudflarestorage.com/<bucket>
import { AwsClient } from "aws4fetch";

const CARPETA = "users/profilePicture";
export const TIPOS = { jpg: "image/jpeg", png: "image/png", webp: "image/webp" } as const;
export type Extension = keyof typeof TIPOS;

export class SinBucket extends Error {}

// Read on each call so it sees .env after index.ts runs dotenv.config().
async function pedir(ruta: string, init?: RequestInit) {
  const { S3_ENDPOINT, S3_ACCESS_KEY_ID, S3_SECRET_ACCESS_KEY } = process.env;
  if (!S3_ENDPOINT || !S3_ACCESS_KEY_ID || !S3_SECRET_ACCESS_KEY) {
    throw new SinBucket("Faltan S3_ENDPOINT, S3_ACCESS_KEY_ID o S3_SECRET_ACCESS_KEY en backend/.env");
  }
  const cliente = new AwsClient({ accessKeyId: S3_ACCESS_KEY_ID, secretAccessKey: S3_SECRET_ACCESS_KEY, service: "s3", region: "auto" });
  return cliente.fetch(`${S3_ENDPOINT.replace(/\/+$/, "")}/${ruta}`, init);
}

export async function subirFoto(archivo: string, bytes: Buffer, ext: Extension) {
  const res = await pedir(`${CARPETA}/${archivo}`, { method: "PUT", body: new Uint8Array(bytes), headers: { "Content-Type": TIPOS[ext] } });
  if (!res.ok) throw new Error(`Bucket PUT: HTTP ${res.status}`);
}

export async function borrarFoto(archivo: string) {
  const res = await pedir(`${CARPETA}/${archivo}`, { method: "DELETE" });
  if (!res.ok) throw new Error(`Bucket DELETE: HTTP ${res.status}`);
}

// null if the picture doesn't exist
export async function leerFoto(archivo: string) {
  const res = await pedir(`${CARPETA}/${archivo}`);
  if (res.status === 404) return null;
  if (!res.ok) throw new Error(`Bucket GET: HTTP ${res.status}`);
  return Buffer.from(await res.arrayBuffer());
}

// Each user's README: one markdown file, overwritten in place. Empty text removes it.
const readme = (idUsuario: string) => `users/readme/${idUsuario}.md`;

// null if they haven't written one
export async function leerReadme(idUsuario: string) {
  const res = await pedir(readme(idUsuario));
  if (res.status === 404) return null;
  if (!res.ok) throw new Error(`Bucket GET: HTTP ${res.status}`);
  return res.text();
}

export async function guardarReadme(idUsuario: string, texto: string) {
  const res = texto
    ? await pedir(readme(idUsuario), { method: "PUT", body: texto, headers: { "Content-Type": "text/markdown; charset=utf-8" } })
    : await pedir(readme(idUsuario), { method: "DELETE" });
  if (!res.ok) throw new Error(`Bucket ${texto ? "PUT" : "DELETE"}: HTTP ${res.status}`);
}
