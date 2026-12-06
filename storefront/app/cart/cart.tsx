"use client";

import Link from "next/link";
import { useEffect, useState } from "react";
import { checkoutURL, saveCartQuantity, useCartQuantity } from "../../lib/cart";
import { formatUSD, MAX_QUANTITY, UNIT_PRICE_CENTS } from "../../lib/product";
import { OrderSummary, ProductImage } from "./summary";

export function Cart({ requestedQuantity }: { requestedQuantity: number | null }) {
  const stored = useCartQuantity(requestedQuantity);
  const [draft, setDraft] = useState<string | null>(null);

  useEffect(() => {
    if (requestedQuantity !== null && new URL(window.location.href).searchParams.has("quantity")) {
      saveCartQuantity(requestedQuantity);
      window.history.replaceState(window.history.state, "", "/cart");
    }
  }, [requestedQuantity]);

  function update(quantity: number) {
    setDraft(null);
    saveCartQuantity(quantity);
  }

  return <main id="main" className="container cg-commerce">
    <Link className="cg-back" href="/"><span aria-hidden="true">←</span> CalculatorGPT</Link>
    <h1>Your cart</h1>
    {stored === null ? <p className="cg-placeholder" role="status">Loading your cart…</p> : stored === 0 ?
      <div className="cg-empty">
        <ProductImage />
        <div><h2>Your cart is empty.</h2><p>Add CalculatorGPT to review your order.</p>
          <button className="primary cg-inline-action" onClick={() => update(1)}>Add CalculatorGPT</button>
        </div>
      </div> :
      <div className="cg-commerce-grid">
        <div className="cg-card">
          <article className="cg-line-item">
            <ProductImage />
            <div className="cg-item-info"><h2><Link href="/">CalculatorGPT</Link></h2>
              <p>Camera-equipped graphing calculator</p>
              <span className="cg-unit-price">{formatUSD(UNIT_PRICE_CENTS)} each</span>
            </div>
          </article>
          <div className="cg-cart-controls">
            <div><label htmlFor="cart-quantity">Quantity</label>
              <div className="cg-stepper">
                <button type="button" aria-label="Decrease quantity" disabled={stored === 1} onClick={() => update(stored - 1)}>−</button>
                <input id="cart-quantity" name="quantity" type="number" inputMode="numeric" min={1} max={MAX_QUANTITY} value={draft ?? stored}
                  onBlur={() => setDraft(null)}
                  onChange={(event) => {
                    const raw = event.currentTarget.value;
                    if (!/^\d+$/.test(raw) || Number(raw) < 1) setDraft("");
                    else update(Math.min(MAX_QUANTITY, Number(raw)));
                  }} />
                <button type="button" aria-label="Increase quantity" disabled={stored === MAX_QUANTITY} onClick={() => update(stored + 1)}>+</button>
              </div>
            </div>
            <button type="button" className="cg-text-action" onClick={() => update(0)}>Remove</button>
          </div>
        </div>
        <OrderSummary quantity={stored}>
          <a className="primary cg-action" href={checkoutURL(stored)}>Continue to checkout <span aria-hidden="true">→</span></a>
        </OrderSummary>
      </div>}
  </main>;
}
