import type { ReactNode } from "react";
import { chatGPTSignOutPath } from "../../app/chatgpt-auth";
import type { CustomerOrder } from "../../lib/customer-store";

const dateFormatter = new Intl.DateTimeFormat("en-US", { month: "short", day: "numeric", year: "numeric", timeZone: "UTC" });

export const dateLabel = (timestamp: string) => dateFormatter.format(new Date(timestamp));
export const orderRef = (id: string) => id.slice(0, 8).toUpperCase();
export function RequestStatus({ order }: { order: CustomerOrder }) {
  return <span className="cust-status">{order.status === "requested" ? "Request received" : order.status}</span>;
}

export function AccountFrame({ active, title, children }: { active: "orders" | "account"; title: string; children: ReactNode }) {
  return <main id="main-content" className="container cust-page">
    <div className="cust-page-head">
      <div><p className="cust-kicker">CUSTOMER ACCOUNT</p><h1>{title}</h1></div>
      <a className="cust-text-link" target="_top" href={chatGPTSignOutPath("/")}>Sign out</a>
    </div>
    <nav className="cust-tabs" aria-label="Customer account">
      <a aria-current={active === "orders" ? "page" : undefined} href="/dashboard">Dashboard</a>
      <a aria-current={active === "account" ? "page" : undefined} href="/account">Account settings</a>
    </nav>
    {children}
  </main>;
}

export function AccessFrame({ title, detail, children }: { title: string; detail: string; children: ReactNode }) {
  return <main id="main-content" className="container cust-access">
    <section className="cust-access-card">
      <div className="cust-form-pane">
        <p className="cust-kicker">CUSTOMER ACCOUNT</p>
        <h1>{title}</h1><p className="cust-description">{detail}</p>
        <div className="cust-form-content">{children}</div>
      </div>
      <figure className="cust-product-image"><img src="/assets/screens/menu-device.webp" alt="CalculatorGPT prototype with the main menu displayed" /><figcaption>CalculatorGPT <span>·</span> TI-84 Plus CE Python</figcaption></figure>
    </section>
  </main>;
}
