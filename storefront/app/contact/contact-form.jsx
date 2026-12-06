"use client";

import { useRef, useState } from "react";

const topics = ["Product question", "Availability", "Delivery", "Account or order", "Other"];

export default function ContactForm() {
  const attempt = useRef(null);
  const busy = useRef(false);
  const [phase, setPhase] = useState("ready");
  const [error, setError] = useState("");

  async function submit(event) {
    event.preventDefault();
    if (busy.current) return;
    const form = event.currentTarget;
    const fields = new FormData(form);
    const message = String(fields.get("message") || "").trim();
    if (!message) {
      form.elements.message.setCustomValidity("Enter your message.");
      form.elements.message.reportValidity();
      return;
    }
    const input = {
      email: String(fields.get("email") || "").trim(),
      quantity: 1,
      message: `Contact — ${fields.get("topic")}\n${message}`,
      website: String(fields.get("website") || ""),
    };
    busy.current = true;
    setError("");
    setPhase("sending");

    try {
      const signature = JSON.stringify(input);
      if (attempt.current?.signature !== signature) {
        attempt.current = { signature, id: crypto.randomUUID() };
      }
      const response = await fetch("/api/inquiries", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ ...input, requestId: attempt.current.id }),
      });
      const result = await response.json().catch(() => null);
      if (!response.ok || result?.ok !== true) {
        throw new Error(typeof result?.error === "string" ? result.error : "Receipt could not be confirmed. Please try again.");
      }
      form.reset();
      attempt.current = null;
      setPhase("saved");
    } catch (problem) {
      setPhase("ready");
      setError(problem instanceof TypeError ? "Check your connection and try again." : problem instanceof Error ? problem.message : "Please try again.");
    } finally {
      busy.current = false;
    }
  }

  return (
    <>
      <p role="status" aria-live="polite" className={phase === "saved" ? "help-success" : "help-sr-only"}>
        {phase === "saved" ? "Message received. We’ve saved your question and reply email." : phase === "sending" ? "Sending your message." : ""}
      </p>
      {phase === "saved" ? <button type="button" className="help-secondary" onClick={() => setPhase("ready")}>Send another message</button> : (
        <form onSubmit={submit} className="help-form">
          <label>Email address<input name="email" type="email" maxLength={254} autoComplete="email" required placeholder="you@example.com" /></label>
          <label>Topic<select name="topic" defaultValue={topics[0]}>{topics.map(topic => <option key={topic}>{topic}</option>)}</select></label>
          <label>Message<textarea name="message" required maxLength={1450} rows={5} onInput={event => event.currentTarget.setCustomValidity("")} /></label>
          <label hidden>Website<input name="website" autoComplete="off" tabIndex={-1} /></label>
          <p className="help-note">We’ll use your email to reply to this message.</p>
          {error && <p className="help-error" role="alert">{error}</p>}
          <button className="help-action" type="submit" disabled={phase === "sending"}>{phase === "sending" ? "Sending…" : "Send message"}</button>
        </form>
      )}
    </>
  );
}
