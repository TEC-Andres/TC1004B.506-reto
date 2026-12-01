import type { Metadata } from "next";
import { Legal } from "@/components/Legal";

export const metadata: Metadata = { title: "Privacy" };

export default function Privacy() {
  return (
    <Legal
      title="Privacy"
      sections={[
        ["What is stored", "Your user name, a hash of your password, your profile photo, your RFID card, your box permissions, the record of box accesses and tool movements, and the questions asked to the AI assistant."],
        ["Why", "To control who can open each box and to show who has each tool."],
        ["Who can see it", "People signed in to the dashboard of this ToolNest installation."],
        ["Cookies", "One essential cookie keeps you signed in. The demo video is served by Vimeo; you can turn it off under “Manage cookies”."],
        ["Your requests", "Ask your ToolNest administrator to correct or delete your data."],
      ]}
    />
  );
}
