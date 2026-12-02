export const TIPOS = ["image/jpeg", "image/png", "image/webp"];
const LADO = 256;

// Center-crops to the ancho:alto shape and shrinks a picture before upload, keeping its format.
export async function reducir(archivo: File, ancho = LADO, alto = LADO) {
  const img = await createImageBitmap(archivo);
  const escala = Math.min(img.width / ancho, img.height / alto);
  const [w, h] = [ancho * escala, alto * escala];
  const canvas = document.createElement("canvas");
  canvas.width = ancho;
  canvas.height = alto;
  canvas.getContext("2d")!.drawImage(img, (img.width - w) / 2, (img.height - h) / 2, w, h, 0, 0, ancho, alto);
  img.close();
  return canvas.toDataURL(archivo.type, 0.85);
}
