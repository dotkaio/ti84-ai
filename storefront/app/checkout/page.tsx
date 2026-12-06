import { getChatGPTUser } from "../chatgpt-auth";
import { parseQuantity } from "../../lib/product";
import { Checkout } from "./checkout";

export const dynamic = "force-dynamic";
export const metadata = { title: "Checkout" };

export default async function CheckoutPage({ searchParams }: {
  searchParams: Promise<{ quantity?: string | string[] }>;
}) {
  const [{ quantity }, user] = await Promise.all([searchParams, getChatGPTUser()]);
  const requestedQuantity = quantity === undefined ? null : parseQuantity(Array.isArray(quantity) ? quantity[0] : quantity);
  return <Checkout quantity={requestedQuantity} buyer={user ? { id: user.userId, email: user.email } : null} />;
}
