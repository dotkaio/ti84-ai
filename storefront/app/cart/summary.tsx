import Image from "next/image";
import { DELIVERY_DAYS, fulfillmentLabel, formatUSD, UNIT_PRICE_CENTS } from "../../lib/product";

export function OrderSummary({ quantity, children }: { quantity: number; children: React.ReactNode }) {
  return <aside className="cg-summary" aria-labelledby="summary-title">
    <h2 id="summary-title">Order summary</h2>
    <dl>
      <div><dt>Unit price</dt><dd>{formatUSD(UNIT_PRICE_CENTS)}</dd></div>
      <div><dt>Quantity</dt><dd>{quantity}</dd></div>
      <div><dt>Estimated delivery</dt><dd>{fulfillmentLabel(DELIVERY_DAYS)} after confirmation</dd></div>
      <div className="cg-subtotal"><dt>Subtotal</dt><dd>{formatUSD(UNIT_PRICE_CENTS * quantity)}</dd></div>
    </dl>
    {children}
  </aside>;
}

export function ProductImage() {
  return <Image unoptimized width={132} height={132} className="cg-thumbnail" src="/assets/screens/menu-device.webp" alt="CalculatorGPT with the main menu on its display" />;
}
