export const UNIT_PRICE_CENTS = 49_900;
export const DELIVERY_DAYS = 14;
export const MAX_QUANTITY = 99;

const dollars = new Intl.NumberFormat("en-US", {
  style: "currency", currency: "USD", minimumFractionDigits: 0, maximumFractionDigits: 2,
});

export function formatUSD(cents: number) {
  return dollars.format(cents / 100);
}

export function parseQuantity(raw: unknown): number {
  if (typeof raw !== "string" && typeof raw !== "number") return 1;
  const text = String(raw);
  if (!/^\d+$/.test(text)) return 1;
  return Math.min(MAX_QUANTITY, Math.max(1, Number(text)));
}

export function fulfillmentLabel(days: number): string {
  return days === 14 ? "2 weeks" : `${days} days`;
}
