import { parseQuantity } from "../../lib/product";
import { Cart } from "./cart";

export const metadata = { title: "Cart" };

export default async function CartPage({ searchParams }: {
  searchParams: Promise<{ quantity?: string | string[] }>;
}) {
  const { quantity } = await searchParams;
  const requestedQuantity = quantity === undefined ? null : parseQuantity(Array.isArray(quantity) ? quantity[0] : quantity);
  return <Cart requestedQuantity={requestedQuantity} />;
}
