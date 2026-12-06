import { DELIVERY_DAYS, UNIT_PRICE_CENTS, formatUSD, fulfillmentLabel } from "../../lib/product";
import ContactForm from "./contact-form";

export const metadata = {
  title: "Contact",
  description: "Ask about CalculatorGPT hardware, delivery, or product availability.",
};

export default function ContactPage() {
  return (
    <main id="main" className="help-page">
      <div className="container">
        <nav className="help-crumbs" aria-label="Breadcrumb">
          <a href="/">Store</a><span aria-hidden="true">/</span><span aria-current="page">Contact</span>
        </nav>
        <div className="help-heading">
          <h1>Contact</h1>
          <p>Ask about CalculatorGPT hardware, product availability, or shipping to your area.</p>
        </div>
        <div className="help-grid">
          <section className="help-panel" aria-labelledby="contact-form-heading">
            <h2 id="contact-form-heading">Send a message</h2>
            <ContactForm />
          </section>
          <aside className="help-aside" aria-labelledby="contact-answers">
            <h2 id="contact-answers">Quick answers</h2>
            <details open>
              <summary>Where can I check whether ordering is open?</summary>
              <p>Review <a href="/cart">your cart</a> and continue to checkout for current payment availability. Sending an inquiry here does not place an order.</p>
            </details>
            <details>
              <summary>What does CalculatorGPT cost?</summary>
              <p>CalculatorGPT costs {formatUSD(UNIT_PRICE_CENTS)} USD per unit, payable in full at checkout.</p>
            </details>
            <details>
              <summary>When can I expect delivery?</summary>
              <p>Estimated delivery is {fulfillmentLabel(DELIVERY_DAYS)} after order confirmation. See the <a href="/delivery">delivery details</a> for how the estimate works.</p>
            </details>
            <details>
              <summary>Where can I find my account?</summary>
              <p>Sign in and open <a href="/dashboard">your dashboard</a> to view your account.</p>
            </details>
          </aside>
        </div>
      </div>
    </main>
  );
}
