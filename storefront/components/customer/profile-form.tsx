"use client";

import { useState, type FormEvent } from "react";

export function ProfileForm({ initialName, email, enroll = false, next = "/dashboard" }: {
  initialName: string; email: string; enroll?: boolean; next?: string;
}) {
  const [name, setName] = useState(initialName);
  const [savedName, setSavedName] = useState(initialName);
  const [pending, setPending] = useState(false);
  const [notice, setNotice] = useState("");
  const [error, setError] = useState("");
  async function save(event: FormEvent<HTMLFormElement>) {
    event.preventDefault();
    if (pending) return;
    setPending(true); setNotice(""); setError("");
    try {
      const response = await fetch("/api/profile", {
        method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify({ displayName: name.trim() }),
      });
      if (!response.ok) {
        const data = await response.json().catch(() => null) as { error?: string } | null;
        throw new Error(data?.error || "We couldn’t save your profile. Please try again.");
      }
      if (enroll) {
        window.location.assign(next);
        return;
      }
      setSavedName(name.trim()); setName(name.trim()); setNotice("Your profile has been saved.");
    } catch (problem) {
      setError(problem instanceof Error ? problem.message : "We couldn’t save your profile. Please try again.");
    } finally {
      setPending(false);
    }
  }
  return <form onSubmit={save} className="cust-form">
    <dl><dt>Account email</dt><dd className="cust-readonly">{email}</dd></dl>
    <div><label htmlFor="display-name">Display name <span>(optional)</span></label>
      <input id="display-name" autoComplete="nickname" type="text" maxLength={80} value={name} onChange={(event) => {setName(event.target.value); setNotice(""); setError("");}} />
    </div>
    <button className="cust-btn" type="submit" disabled={pending || (!enroll && name.trim() === savedName)}>
      {pending ? "Saving…" : enroll ? "Create account and continue" : "Save changes"}
    </button>
    {error && <p className="cust-error" role="alert">{error}</p>}
    {notice && <p className="cust-notice" role="status">{notice}</p>}
  </form>;
}
