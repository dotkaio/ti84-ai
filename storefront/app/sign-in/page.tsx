import { redirect } from "next/navigation";
import { chatGPTSignInPath, getChatGPTUser } from "../chatgpt-auth";
import { AccessFrame } from "../../components/customer/views";
import { customerDestination, customerEntryPath, type CustomerSearchParams } from "../../lib/customer-navigation";

export const dynamic = "force-dynamic";
export const metadata = { title: "Sign in" };

export default async function SignIn({ searchParams }: { searchParams: CustomerSearchParams }) {
  const next = customerDestination((await searchParams).next);
  if (await getChatGPTUser()) redirect(next);
  return <AccessFrame title="Sign in" detail="Sign in with your ChatGPT account to manage your CalculatorGPT profile and availability requests.">
    <a className="cust-btn" target="_top" href={chatGPTSignInPath(next)}>Sign in with ChatGPT</a>
    <p className="cust-switch">New to CalculatorGPT? <a href={customerEntryPath("/sign-up", next)}>Create an account</a></p>
  </AccessFrame>;
}
