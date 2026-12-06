import { env } from "cloudflare:workers";
import { redirect } from "next/navigation";
import { getChatGPTUser } from "../chatgpt-auth";
import { AccountFrame } from "../../components/customer/views";
import { ProfileForm } from "../../components/customer/profile-form";
import { getProfile } from "../../lib/customer-store";

export const dynamic = "force-dynamic";
export const metadata = { title: "Account settings" };

export default async function Account() {
  const user = await getChatGPTUser();
  if (!user) redirect("/sign-in?next=%2Faccount");
  if (!env.DB) throw new Error("Customer profiles are temporarily unavailable.");
  const profile = await getProfile(env.DB, user.userId);
  return <AccountFrame active="account" title="Account settings">
    <section className="cust-panel cust-settings">
      <h2>Your profile</h2>
      <ProfileForm initialName={(profile?.displayName ?? user.fullName ?? "").slice(0, 80)} email={user.email} />
    </section>
  </AccountFrame>;
}
