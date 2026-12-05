"use client";

import { useRef, useState } from "react";

const photos = [
  { id: "full", label: "Full view", alt: "CalculatorGPT concept render with a black case and teal graph on the display" },
  { id: "display", label: "Display", alt: "Close-up of the display on the CalculatorGPT concept render" },
  { id: "camera", label: "Camera", alt: "Close-up of the proposed camera position on CalculatorGPT" },
];

const hardware = [
  ["Platform", "TI-84 Plus CE Python"],
  ["Controller", "Seeed Studio XIAO"],
  ["Camera position", "Upper-right corner of the proposed enclosure"],
  ["Current testing", "Internal fit and calculator-to-controller communication"],
];

const faq = [
  ["Can I order CalculatorGPT today?", "You can send a purchase inquiry now. Production pricing, availability, and shipping dates are still to be confirmed. Sending an inquiry is free and does not reserve a unit."],
  ["Is it a complete calculator or a kit?", "The prototype uses a modified TI-84 Plus CE Python. The final sales configuration is still open. If you prefer a complete calculator or a kit, include that in your inquiry."],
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

function Brand() {
  return <a className="brand" href="#overview" aria-label="CalculatorGPT home"><span className="brand-icon"><Lens size={21}/></span><span>CalculatorGPT</span></a>;
}

function Photo({ at }) {
  const item = photos[at];
  return <span className={`photo photo-${item.id}`}><img src={at === 0 ? "/assets/hero.webp" : "/assets/detail.webp"} alt={item.alt} draggable="false" /></span>;
}

function Gallery() {
  const [at, setAt] = useState(0);
  const modal = useRef(null);
  function thumbs() {
    return <div className="gallery-tabs" role="group" aria-label="Product views">{photos.map((photo, i) => <button key={photo.id} type="button" aria-pressed={i === at} onClick={() => setAt(i)}><span className="thumbnail" aria-hidden="true"><Photo at={i}/></span>{photo.label}</button>)}</div>;
  }
  return <div className="gallery">
    <div className="stage"><Photo at={at}/><span className="caption">Concept render</span><button className="image-action" type="button" onClick={() => modal.current?.showModal()} aria-label="Enlarge product view"><Lens kind="expand" size={18}/></button></div>
    {thumbs()}
    <dialog ref={modal} className="image-dialog" aria-label="CalculatorGPT product gallery" onClick={e => { if (e.target === e.currentTarget) modal.current?.close(); }}>
      <div className="stage"><Photo at={at}/><span className="caption">Concept render</span><button className="image-action" type="button" aria-label="Close gallery" onClick={() => modal.current?.close()}><Lens kind="close" /></button></div>{thumbs()}
    </dialog>
  </div>;
}

function Inquiry({ modal }) {
  const [phase, setPhase] = useState("ready");
  const [error, setError] = useState("");
  const attempt = useRef({ body: "", id: "" });
  const busy = useRef(false);
  function dismiss() { if (!busy.current) modal.current?.close(); }
  async function submit(event) {
    event.preventDefault();
    if (busy.current) return;
    busy.current = true;
    const form = event.currentTarget;
    const fields = new FormData(form);
    const values = { email: fields.get("email").trim(), quantity: Number(fields.get("quantity")), message: fields.get("message").trim(), website: fields.get("website") || "" };
    setPhase("sending");
    setError("");
    try {
      const body = JSON.stringify(values);
      if (body !== attempt.current.body) attempt.current = { body, id: crypto.randomUUID() };
      const response = await fetch("/api/inquiries", { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify({ ...values, requestId: attempt.current.id }) });
      const receipt = await response.json().catch(() => null);
      if (!response.ok || receipt?.ok !== true) throw new Error(typeof receipt?.error === "string" ? receipt.error : "Receipt could not be confirmed. Please try again.");
      form.reset();
      attempt.current = { body: "", id: "" };
      setPhase("saved");
    } catch (problem) {
      setError(problem instanceof TypeError ? "Check your connection and try again." : problem instanceof Error ? problem.message : "Please try again.");
      setPhase("ready");
    } finally { busy.current = false; }
  }
  return <dialog ref={modal} className="inquiry-dialog" aria-labelledby="inquiry-heading" onClose={() => { setError(""); setPhase("ready"); }} onCancel={e => { if (busy.current) e.preventDefault(); }} onClick={e => { if (e.target === e.currentTarget) dismiss(); }}>
    <div className="dialog-shell"><div className="modal-top"><span className="modal-brand"><Lens size={19}/> CalculatorGPT</span><button type="button" className="round" onClick={dismiss} disabled={phase === "sending"} aria-label="Close inquiry"><Lens kind="close"/></button></div>
    {phase === "saved" ? <div role="status" className="confirmation"><span className="check"><Lens kind="check"/></span><h2 id="inquiry-heading">Inquiry received</h2><p>We’ve saved your CalculatorGPT inquiry and reply email.</p><button type="button" className="primary" onClick={dismiss}>Done</button></div>
    : <><h2 id="inquiry-heading">Purchase inquiry</h2><p>Ask about CalculatorGPT pricing, hardware, or availability.</p><form onSubmit={submit}>
      <label>Reply email<input type="email" name="email" autoComplete="email" maxLength={254} placeholder="you@example.com" required /></label>
      <label>Quantity<input type="number" name="quantity" defaultValue={1} min={1} max={99} step={1} required /></label>
      <label>Your question <span>(optional)</span><textarea name="message" rows={3} maxLength={1500}/></label>
      <label hidden>Website<input name="website" tabIndex={-1} autoComplete="off" /></label>
      <p className="helper">We’ll use your email to reply to this inquiry.</p>
      {error && <p role="alert" className="error">{error}</p>}
      <button className="primary" type="submit" disabled={phase === "sending"}><Lens kind="mail" size={18}/>{phase === "sending" ? "Sending…" : "Send inquiry"}</button>
    </form></>}</div>
  </dialog>;
}

export default function Storefront() {
  const inquiry = useRef(null);
  const openInquiry = () => inquiry.current?.showModal();
  return <><a href="#overview" className="skip">Skip to product</a>
    <header><div className="container topbar"><Brand/><nav aria-label="Main navigation"><a href="#overview">Overview</a><a href="#hardware">Hardware</a><a href="#questions">FAQ</a></nav><button type="button" className="nav-inquiry" onClick={openInquiry}><Lens kind="mail" size={16}/>Purchase inquiry</button></div></header>
    <main>
      <section id="overview" className="container overview"><div className="breadcrumbs">Hardware <span>/</span> Graphing calculators <span>/</span> <strong>CalculatorGPT</strong></div>
        <div className="hero"><Gallery/><div className="product"><span className="availability"><i/>Prototype in development</span><h1>CalculatorGPT</h1><p className="product-type">Camera-equipped graphing calculator</p><p className="intro">A TI-84 Plus CE Python hardware project exploring image input with a compact camera and a Seeed Studio XIAO controller.</p>
          <div className="feature-row"><div><Lens/><span>TI-84 Plus CE Python</span></div><div><Lens kind="chip"/><span>XIAO controller</span></div><div><Lens kind="camera"/><span>Camera module</span></div></div>
          <div className="purchase"><h2>Pricing &amp; availability</h2><p>Production pricing and a release date are pending.</p><button type="button" className="primary" onClick={openInquiry}><Lens kind="mail" size={19}/>Ask about availability</button></div>
        </div></div>
      </section>
      <section id="hardware" className="hardware"><div className="container detail-layout"><div className="section-copy"><p className="eyebrow">HARDWARE</p><h2>Inside CalculatorGPT</h2><p>The prototype aims to fit the camera and controller inside the original calculator shell while keeping the keypad and display in place.</p></div><dl className="specs">{hardware.map(([k,v]) => <div key={k}><dt>{k}</dt><dd>{v}</dd></div>)}</dl></div></section>
      <section id="questions" className="container detail-layout faq"><div className="section-copy"><p className="eyebrow">FAQ</p><h2>Before you inquire</h2></div><div className="questions">{faq.map(([q,a]) => <details key={q}><summary>{q}<Lens kind="plus" size={18}/></summary><p>{a}</p></details>)}</div></section>
    </main><footer><div className="container foot"><Brand/><nav aria-label="Footer navigation"><a href="#hardware">Hardware</a><a href="#questions">FAQ</a><button type="button" onClick={openInquiry}>Purchase inquiry</button></nav></div></footer><Inquiry modal={inquiry}/></>;
}
