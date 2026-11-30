import express from "express";
import cors from "cors";
import dotenv from "dotenv";
import prisma from "./lib/prisma.js";
import { leerTabla } from "./lib/toolnest.js";

dotenv.config();

const app = express();
const port = Number(process.env.PORT) || 3001;

app.use(cors());
app.use(express.json());

app.get("/health", (_req, res) => {
  res.json({ status: "ok" });
});

app.get("/users", async (_req, res) => {
  const users = await prisma.user.findMany();
  res.json(users);
});

app.post("/users", async (req, res) => {
  const { email, name } = req.body;
  const user = await prisma.user.create({ data: { email, name } });
  res.status(201).json(user);
});

// One GET per ToolNest table, as frontend/src/lib/api.ts expects (/api/<endpoint> is proxied here).
app.get("/:endpoint", async (req, res, next) => {
  try {
    const rows = await leerTabla(req.params.endpoint, Number(req.query.limit) || undefined);
    if (!rows) return next(); // not a ToolNest endpoint
    res.json(rows);
  } catch (e) {
    console.error(`ToolNest ${req.params.endpoint}:`, e);
    res.status(502).json({ error: "ToolNest database error" });
  }
});

app.listen(port, () => {
  console.log(`Backend listening on http://localhost:${port}`);
});