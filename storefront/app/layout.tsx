import type { Metadata } from "next";
import { chatGPTSignOutPath, getChatGPTUser } from "./chatgpt-auth";
import "./globals.css";
import "./help.css";
import "./customer.css";
import "./checkout.css";

export const dynamic = "force-dynamic";

export const metadata: Metadata = {
  icons: { icon: "/favicon.svg" },
  title: { default: "CalculatorGPT | Camera-equipped graphing calculator", template: "%s | CalculatorGPT" },
  description: "Explore CalculatorGPT, a $499 camera-equipped graphing calculator. Estimated delivery is two weeks after order confirmation.",
  applicationName: "CalculatorGPT",
  openGraph: { title: "CalculatorGPT", description: "A $499 camera-equipped TI-84 Plus CE Python graphing calculator.", type: "website" },
};

function Brand() {
  return <a href="/" className="brand" aria-label="CalculatorGPT home">
    <span className="brand-icon" aria-hidden="true"><svg width="21" height="21" viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="1.65" strokeLinecap="round">
      <rect x="5.5" y="2" width="13" height="20" rx="2.3"/><path d="M9 6h6m-6 4h6m-6 4h1m4 0h1m-6 4h1m4 0h1"/>
    </svg></span><span>CalculatorGPT</span></a>;
}

function CartLink() {
  return <a className="store-cart-link" href="/cart"><svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="1.7" strokeLinecap="round" strokeLinejoin="round" aria-hidden="true"><path d="M3 4h2l2.5 11h10.9l2-8H6"/><circle cx="9" cy="19" r="1"/><circle cx="17" cy="19" r="1"/></svg>Cart</a>;
}

export default async function RootLayout({ children }: Readonly<{ children: React.ReactNode }>) {
  const user = await getChatGPTUser();
  return <html lang="en"><body>
    <a className="skip" href="#store-content">Skip to content</a>
    <header className="store-header"><div className="container topbar">
      <Brand/>
      <nav className="store-desktop-nav" aria-label="Store navigation"><a href="/">Calculator</a><a href="/delivery">Delivery</a><a href="/contact">Contact</a></nav>
      <div className="store-actions">
        <a className="session-shortcut" href={user ? "/dashboard" : "/sign-in"}>{user ? "Dashboard" : "Sign in"}</a>
        {!user && <a className="store-create" href="/sign-up">Sign up</a>}
        <CartLink/>
        <details className="store-menu"><summary aria-label="Store menu"><svg width="21" height="21" viewBox="0 0 24 24" aria-hidden="true" stroke="currentColor" strokeWidth="1.6" strokeLinecap="round"><path d="M3 6h18M3 12h18M3 18h18"/></svg></summary>
          <nav aria-label="More navigation"><a href="/">Calculator</a><a href="/delivery">Delivery</a><a href="/contact">Contact</a>{user ? <><a href="/dashboard">Dashboard</a><a href="/account">Account settings</a><a href={chatGPTSignOutPath("/")} target="_top">Sign out</a></> : <><a href="/sign-in">Sign in</a><a href="/sign-up">Create account</a></>}</nav>
        </details>
      </div>
    </div></header>
    <div id="store-content" tabIndex={-1}>{children}</div>
    <footer><div className="container foot"><Brand/><nav aria-label="Footer navigation"><a href="/privacy">Privacy</a><a href="/delivery">Delivery</a><a href="/contact">Contact</a><a href={user ? "/dashboard" : "/sign-in"}>{user ? "Dashboard" : "Sign in"}</a><a href={user ? "/account" : "/sign-up"}>{user ? "Account settings" : "Sign up"}</a>{user && <a href={chatGPTSignOutPath("/")} target="_top">Sign out</a>}</nav></div></footer>
  </body></html>;
}
