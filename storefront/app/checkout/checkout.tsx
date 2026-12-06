"use client";

import { useEffect, useRef, useState } from "react";
import { checkoutURL, saveCartQuantity, useCartQuantity } from "../../lib/cart";
import { OrderSummary, ProductImage } from "../cart/summary";

type Buyer = { id: string; email: string };
const uuid = /^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/i;

function requestKey(owner: string, quantity: number) {
  return `calculatorgpt.pending.${encodeURIComponent(owner)}.${quantity}`;
}

function getRequestId(key: string): string {
  let id: string | null = null;
  for (const storage of ["localStorage", "sessionStorage"] as const) {
    try {
      const store = window[storage];
      const previous = store.getItem(key);
      if (previous && uuid.test(previous)) return previous;
      id ??= crypto.randomUUID();
      store.setItem(key, id);
      return id;
    } catch {
      // Try the next storage area before falling back to this history entry.
    }
  }
  const previous = window.history.state?.[key];
  if (typeof previous === "string" && uuid.test(previous)) return previous;
  id ??= crypto.randomUUID();
  window.history.replaceState({ ...window.history.state, [key]: id }, "");
  return id;
}

function clearRequestId(key: string) {
  for (const storage of ["localStorage", "sessionStorage"] as const) {
    try { window[storage].removeItem(key); } catch { /* Storage may be disabled. */ }
  }
  if (window.history.state?.[key]) {
    const state = { ...window.history.state };
    delete state[key];
    window.history.replaceState(state, "");
  }
}

export function Checkout({ quantity, buyer }: { quantity: number | null; buyer: Buyer | null }) {
  const stored = useCartQuantity(quantity);
  const selected = quantity ?? stored;
  const [phase, setPhase] = useState<"ready" | "sending" | "failed" | "expired">("ready");
  const [error, setError] = useState("");
  const submitting = useRef(false);

  useEffect(() => {
    if (quantity !== null) saveCartQuantity(quantity);
  }, [quantity]);

  useEffect(() => {
    if (quantity === null && stored && stored > 0) window.location.replace(checkoutURL(stored));
  }, [quantity, stored]);

  async function submit(event: React.FormEvent) {
    event.preventDefault();
    if (!buyer || !selected || submitting.current) return;
    submitting.current = true;
    setPhase("sending");
    setError("");
    const key = requestKey(buyer.id, selected);
    try {
      const requestId = getRequestId(key);
      const response = await fetch("/api/order-requests", {
        method: "POST",
        credentials: "same-origin",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ requestId, quantity: selected }),
      });
      if (response.status === 401) {
        setPhase("expired");
        return;
      }
      if (!response.ok) throw new Error("request");
      const body: unknown = await response.json();
      if (!body || typeof body !== "object" || !("id" in body) || typeof body.id !== "string" || !body.id) throw new Error("receipt");
      window.location.replace(`/orders/${encodeURIComponent(body.id)}`);
      clearRequestId(key);
    } catch {
      setError("We couldn’t verify that your request went through. Try again to check or complete the same request.");
      setPhase("failed");
    } finally {
      submitting.current = false;
    }
  }

  const next = selected ? encodeURIComponent(checkoutURL(selected)) : "";
  const signIn = `/sign-in?next=${next}`;
  return <main id="main" className="container cg-commerce">
    <a className="cg-back" href={selected ? `/cart?quantity=${selected}` : "/cart"}><span aria-hidden="true">←</span> Back to cart</a>
    <h1>Checkout</h1>
    {selected === null || (quantity === null && selected > 0) ?
      <p className="cg-placeholder" role="status">Loading your cart…</p> :
      selected === 0 ?
        <div className="cg-empty"><ProductImage /><div><h2>Your cart is empty.</h2><p>Add CalculatorGPT to review pricing and payment availability.</p>
          <a className="primary cg-inline-action" href="/cart?quantity=1">Add CalculatorGPT</a></div></div> :
        <div className="cg-commerce-grid">
          <div className="cg-card">
            <article className="cg-line-item"><ProductImage /><div className="cg-item-info">
              <h2>CalculatorGPT</h2><p>Camera-equipped graphing calculator</p>
              <a className="cg-text-link" href={`/cart?quantity=${selected}`}>Edit cart</a>
            </div></article>
            <details className="cg-availability-request">
              <summary>Request availability instead</summary>
              <div className="cg-request-body">
                {buyer ? <>
                  <p>Send the store your requested quantity and reply email. You can track the availability request in your account.</p>
                  <h3>Reply email</h3><p className="cg-email">{buyer.email}</p>
                  {phase === "expired" ?
                    <div className="cg-checkout-feedback" role="status">
                      <p>Your session expired. Sign in to send your availability request.</p>
                      <a className="cg-quiet-button" href={signIn}>Sign in again</a>
                    </div> :
                    <form className="cg-checkout-form" onSubmit={submit}>
                      {error && <p className="error" role="alert">{error}</p>}
                      <button className="cg-quiet-button" type="submit" disabled={phase === "sending"}>
                        {phase === "sending" ? "Sending request…" : "Send availability request"}
                      </button>
                    </form>}
                </> : <>
                  <p>Sign in to ask about availability for this quantity and track the request in your account.</p>
                  <div className="cg-auth-actions"><a className="cg-quiet-button" href={signIn}>Sign in</a>
                    <a className="cg-text-link" href={`/sign-up?next=${next}`}>Create an account</a></div>
                </>}
              </div>
            </details>
          </div>
          <OrderSummary quantity={selected}>
            <section className="cg-payment-status" aria-labelledby="payment-status">
              <h3 id="payment-status">Online payment is not open yet.</h3>
              <a className="cg-text-link" href="/contact">Contact the store</a>
            </section>
          </OrderSummary>
        </div>}
  </main>;
}
