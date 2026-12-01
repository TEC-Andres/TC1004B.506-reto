import assert from "node:assert/strict";
import { test } from "node:test";
import { CELDA, encender, enfriar, type Rastro } from "./rastro.ts";

test("the cell under the cursor is hottest and everything cools to nothing", () => {
  const r: Rastro = new Map();
  encender(r, 10 * CELDA + 1, 5 * CELDA + 1);
  assert.equal(r.get("10,5"), 1);
  assert.ok(r.get("12,5")! < r.get("11,5")!);
  assert.equal(r.has("14,5"), false);
  enfriar(r, 300);
  assert.equal(r.get("10,5"), 0.5);
  enfriar(r, 300);
  assert.equal(r.size, 0);
});
