export const TIPOS = ["image/jpeg", "image/png", "image/webp"];
const LADO = 256;

// Square-crops and shrinks a picture before upload, keeping its format.
export async function reducir(archivo: File) {
  const img = await createImageBitmap(archivo);
  const lado = Math.min(img.width, img.height);
  const canvas = document.createElement("canvas");
  canvas.width = canvas.height = LADO;
  canvas.getContext("2d")!.drawImage(img, (img.width - lado) / 2, (img.height - lado) / 2, lado, lado, 0, 0, LADO, LADO);
  img.close();
  return canvas.toDataURL(archivo.type, 0.85);
}
