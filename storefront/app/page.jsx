"use client";

import { useRef, useState } from "react";
import { UNIT_PRICE_CENTS, formatUSD } from "../lib/product";

const screens = [
  {
    id: "menu", label: "Main menu", title: "Choose a task",
    source: "Calculator capture",
    detail: "The prototype’s AI84 menu has seven actions. Move the cursor with the arrow keys and press ENTER to choose.",
    alt: "AI84 main menu with Ask a question selected, followed by Chat history, Take photo, Ask about photo, WiFi setup, Forget WiFi and Link status.",
  },
  {
    id: "prompt", label: "Ask a question", title: "Type a question",
    source: "Interface mockup",
    detail: "In Mac USB mode, choosing Ask a question opens the calculator’s text prompt. The Mac relays the request.",
    alt: "Empty QUESTION? prompt on the calculator with a text cursor ready for input.",
  },
  {
    id: "integral", label: "Worked integral", title: "Read a worked integral",
    source: "Calculator capture",
    detail: "The Mac sent a worked integral from a sample equation image over USB. The physical calculator displayed the exact answer, −3/2.",
    alt: "Physical TI-84 screen showing the integral of x squared minus 3x from −1 to 2, the answer −3/2, and F(2) minus F(−1).",
  },
  {
    id: "history", label: "Chat history", title: "Revisit a saved answer",
    source: "Example conversation",
    detail: "The history viewer pages through saved questions and answers on the calculator. This mockup uses a sample exchange.",
    alt: "Chat history example displaying the question What is 6 times 7?, the answer 42, and the page navigation keys.",
  },
];

const hardware = [
  ["Platform", "TI-84 Plus CE Python"],
  ["Controller", "Seeed Studio XIAO"],
  ["Camera position", "Upper-right corner of the proposed enclosure"],
  ["Current testing", "Internal fit and calculator-to-controller communication"],
];

const faq = [
  ["What does CalculatorGPT cost?", "CalculatorGPT is $499 USD per unit. Estimated delivery is two weeks after order confirmation."],
  ["How do I check availability?", "Review your quantity in the cart, then continue to checkout for current payment availability. You can track any availability request you send from your dashboard."],
  ["What does the camera do?", "The prototype explores image input on a graphing calculator. Current testing covers the camera layout and the connection between the calculator and controller. Final software features are still being evaluated."],
];

function Lens({ kind = "device", size = 20 }) {
  const paths = {
    device: <><rect x="5.5" y="2" width="13" height="20" rx="2.3" /><path d="M9 6h6m-6 4h6m-6 4h1m4 0h1m-6 4h1m4 0h1"/></>,
    camera: <><path d="M3 8h4l1.5-2.5h7L17 8h4v12H3z"/><circle cx="12" cy="13.5" r="3.1"/></>,
    chip: <><rect x="6" y="6" width="12" height="12" rx="1.6"/><path d="M9 3v3m6-3v3m-6 12v3m6-3v3M3 9h3m-3 6h3m12-6h3m-3 6h3"/></>,
    expand: <path d="M4 9V4h5m6 0h5v5M4 15v5h5m11-5v5h-5"/>,
    close: <path d="m6 6 12 12m0-12L6 18"/>,
    mail: <><rect x="2.5" y="5" width="19" height="14" rx="2"/><path d="m3.5 7 8.5 6 8.5-6"/></>,
    plus: <path d="M5 12h14m-7-7v14"/>,
    check: <path d="m4 12 5 5L20 6"/>,
  };
  return <svg width={size} height={size} viewBox="0 0 24 24" aria-hidden="true" fill="none" stroke="currentColor" strokeWidth="1.65" strokeLinecap="round" strokeLinejoin="round">{paths[kind]}</svg>;
}

function ScreenPicker({ active, onSelect }) {
  return <div className="gallery-tabs" role="group" aria-label="Calculator screens">
    {screens.map((screen) => <button key={screen.id} type="button" aria-pressed={active === screen.id} onClick={() => onSelect(screen)}>
      <img className="screen-thumb" src={`/assets/screens/${screen.id}.png`} alt="" width={32} height={24} />
      {screen.label}
    </button>)}
  </div>;
}

function Gallery() {
  const [screen, setScreen] = useState(screens[0]);
  const modal = useRef(null);
  return <div className="gallery">
    <div className="stage">
      <img className="device-image" src={`/assets/screens/${screen.id}-device.webp`} alt={`CalculatorGPT mockup. ${screen.alt}`} />
      <span className="caption">Device mockup</span>
      <button className="image-action" type="button" onClick={() => modal.current?.showModal()}><Lens kind="expand" size={16} />Read screen</button>
    </div>
    <ScreenPicker active={screen.id} onSelect={setScreen} />
    <p className="gallery-note" aria-live="polite">{screen.detail}</p>
    <dialog ref={modal} className="image-dialog" aria-labelledby="screen-title" onClick={event => { if (event.target === event.currentTarget) modal.current?.close(); }}>
      <div className="screen-reader-view">
        <div className="screen-heading"><div><p className="screen-source">{screen.source}</p><h2 id="screen-title">{screen.title}</h2></div>
          <button type="button" className="round" aria-label="Close screen view" onClick={() => modal.current?.close()}><Lens kind="close" /></button>
        </div>
        <div className="lcd-frame"><img src={`/assets/screens/${screen.id}.png`} width={320} height={240} alt={screen.alt} /></div>
        <ScreenPicker active={screen.id} onSelect={setScreen} />
        <p className="gallery-note" aria-live="polite">{screen.detail}</p>
      </div>
    </dialog>
  </div>;
}

export default function Storefront() {
  return <main>
      <section id="overview" className="container overview"><div className="breadcrumbs">Hardware <span>/</span> Graphing calculators <span>/</span> <strong>CalculatorGPT</strong></div>
        <div className="hero"><Gallery/><div className="product"><span className="availability"><i/>Prototype in development</span><h1>CalculatorGPT</h1><p className="product-type">Camera-equipped graphing calculator</p><p className="intro">A TI-84 Plus CE Python hardware project exploring image input with a compact camera and a Seeed Studio XIAO controller.</p>
          <div className="feature-row"><div><Lens/><span>TI-84 Plus CE Python</span></div><div><Lens kind="chip"/><span>XIAO controller</span></div><div><Lens kind="camera"/><span>Camera module</span></div></div>
          <div className="purchase"><div className="product-price"><strong>{formatUSD(UNIT_PRICE_CENTS)}</strong><span>USD / unit</span></div>
            <p className="delivery-estimate">Estimated delivery in <strong>2 weeks</strong> after order confirmation. <a href="/delivery">Delivery details</a></p>
            <a className="primary" href="/cart?quantity=1">Choose quantity</a>
            <a className="product-question" href="/contact">Ask about the calculator</a>
          </div>
        </div></div>
      </section>
      <section id="hardware" className="hardware"><div className="container detail-layout"><div className="section-copy"><p className="eyebrow">HARDWARE</p><h2>Inside CalculatorGPT</h2><p>The prototype aims to fit the camera and controller inside the original calculator shell while keeping the keypad and display in place.</p></div><dl className="specs">{hardware.map(([k,v]) => <div key={k}><dt>{k}</dt><dd>{v}</dd></div>)}</dl></div></section>
      <section id="questions" className="container detail-layout faq"><div className="section-copy"><p className="eyebrow">FAQ</p><h2>Before you order</h2></div><div className="questions">{faq.map(([q,a]) => <details key={q}><summary>{q}<Lens kind="plus" size={18}/></summary><p>{a}</p></details>)}</div></section>
    </main>;
}
