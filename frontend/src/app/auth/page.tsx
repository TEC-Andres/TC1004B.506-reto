"use client";

import { useRouter } from "next/navigation";
import { Login } from "@/components/Login";

export default function Auth() {
  const router = useRouter();
  return (
    <main className="flex min-h-screen">
      <Login onOk={() => router.replace("/")} />
    </main>
  );
}
