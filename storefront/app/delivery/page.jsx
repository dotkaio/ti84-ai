import { DELIVERY_DAYS, UNIT_PRICE_CENTS, formatUSD, fulfillmentLabel } from "../../lib/product";

export const metadata = {
  title: "Delivery",
  description: "CalculatorGPT unit pricing, checkout availability, and estimated delivery after order confirmation.",
};

export default function DeliveryPage() {
  return (
    <main id="main" className="help-page">
      <div className="container">
        <nav className="help-crumbs" aria-label="Breadcrumb">
          <a href="/">Store</a><span aria-hidden="true">/</span><span aria-current="page">Delivery</span>
        </nav>
        <div className="help-heading">
          <h1>Delivery</h1>
          <p>Estimated delivery is {fulfillmentLabel(DELIVERY_DAYS)} after your CalculatorGPT order is confirmed.</p>
        </div>
        <div className="help-grid">
          <section className="help-panel" aria-labelledby="delivery-summary">
            <h2 id="delivery-summary">Order details</h2>
            <dl className="help-facts">
              <div><dt>Unit price</dt><dd>{formatUSD(UNIT_PRICE_CENTS)} USD</dd></div>
              <div><dt>Payment</dt><dd>In full at checkout</dd></div>
              <div><dt>Delivery estimate starts</dt><dd>At order confirmation</dd></div>
            </dl>
            <a className="help-action" href="/cart">View cart</a>
          </section>
          <section className="help-aside" aria-labelledby="delivery-questions">
            <h2 id="delivery-questions">Delivery questions</h2>
            <details open>
              <summary>Does an availability inquiry start the delivery estimate?</summary>
              <p>No. An inquiry lets you ask a question before buying. To check whether payment is available, open <a href="/cart">your cart</a> and continue to checkout.</p>
            </details>
            <details>
              <summary>How do I check shipping to my area?</summary>
              <p>Send your country or region through the <a href="/contact">contact form</a> to ask about delivery options and any applicable shipping costs.</p>
            </details>
          </section>
        </div>
      </div>
    </main>
  );
}
