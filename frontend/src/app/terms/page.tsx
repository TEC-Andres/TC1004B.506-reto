import type { Metadata } from "next";
import { Legal } from "@/components/Legal";

export const metadata: Metadata = { title: "Terms" };

export default function Terms() {
  return (
    <Legal
      title="Terms of use"
      sections={[
        ["About the project", "ToolNest is an academic project (TC1004B). It is provided as is, without warranties of any kind."],
        ["Accounts", "An administrator creates accounts. Keep your password and RFID card to yourself: actions made with them are recorded under your name."],
        ["Acceptable use", "Only access the boxes and data you have permission to use. Do not try to bypass the authentication or the physical security of a box."],
        ["Availability", "The service can change or stop at any time. Do not rely on it as the only protection for valuable equipment."],
      ]}
    />
  );
}
