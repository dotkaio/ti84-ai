export const metadata = { title: "Privacy" };

export default function PrivacyPage() {
  return <main className="help-page"><div className="container">
    <nav className="help-crumbs" aria-label="Breadcrumb"><a href="/">Store</a><span aria-hidden="true">/</span><span aria-current="page">Privacy</span></nav>
    <div className="help-heading"><h1>Privacy</h1><p>What CalculatorGPT saves when you use the store.</p></div>
    <div className="help-grid">
      <section className="help-panel"><h2>Your customer account</h2>
        <p>ChatGPT handles sign-in. The store uses your site-specific account ID to find your profile and availability requests. You can update your optional display name in <a href="/account">account settings</a>.</p>
        <h2>Your cart</h2><p>Your browser remembers the quantity you selected so you can return to your cart.</p>
      </section>
      <section className="help-aside"><h2>Requests and messages</h2>
        <p>When you send an availability request, the store saves your account ID, reply email, quantity, listed price, delivery estimate and submission time. You can view your requests in <a href="/dashboard">your dashboard</a>.</p>
        <p>When you use the contact form, the store saves the email, quantity and message you submit so the seller can respond. For questions about information you’ve submitted, use the <a href="/contact">contact page</a>.</p>
      </section>
    </div>
  </div></main>;
}
