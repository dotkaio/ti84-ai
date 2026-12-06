import { env } from "cloudflare:workers";
import { redirect } from "next/navigation";
import { chatGPTSignInPath, getChatGPTUser } from "../chatgpt-auth";
import { AccessFrame } from "../../components/customer/views";
import { ProfileForm } from "../../components/customer/profile-form";
import { customerDestination, customerEntryPath, type CustomerSearchParams } from "../../lib/customer-navigation";
import { getProfile } from "../../lib/customer-store";

export const dynamic = "force-dynamic";
export const metadata = { title: "Create an account" };

export default async function SignUp({ searchParams }: { searchParams: CustomerSearchParams }) {
  const next = customerDestination((await searchParams).next);
  const user = await getChatGPTUser();
  if (!user) {
    return <AccessFrame title="Create an account" detail="Use ChatGPT to set up your CalculatorGPT customer profile and keep your availability requests in one place.">
      <a className="cust-btn" target="_top" href={chatGPTSignInPath(customerEntryPath("/sign-up", next))}>Continue with ChatGPT</a>
      <p className="cust-switch"><a href="/privacy">How the store uses your account information</a></p>
      <p className="cust-switch">Already have an account? <a href={customerEntryPath("/sign-in", next)}>Sign in</a></p>
    </AccessFrame>;
  }
  if (!env.DB) throw new Error("Customer profiles are temporarily unavailable.");
  if (await getProfile(env.DB, user.userId)) redirect(next);
  return <AccessFrame title="Set up your profile" detail="Confirm the email linked to your account and choose how you’d like to be addressed.">
    <ProfileForm initialName={(user.fullName ?? "").slice(0, 80)} email={user.email} enroll next={next} />
  </AccessFrame>;
}
