const maxBodyBytes = 16_384;
const uuidV4 = /^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/i;

function reject(error: string, status: number) {
  return Response.json({ error }, { status });
}

async function readPayload(request: Request) {
  const reader = request.body?.getReader();
  if (!reader) throw new SyntaxError();
  const decoder = new TextDecoder("utf-8", { fatal: true });
  let body = "";
  let bytes = 0;
  try {
    while (true) {
      const chunk = await reader.read();
      if (chunk.done) break;
      bytes += chunk.value.byteLength;
      if (bytes > maxBodyBytes) {
        await reader.cancel();
        throw new RangeError();
      }
      body += decoder.decode(chunk.value, { stream: true });
    }
    return JSON.parse(body + decoder.decode());
  } finally {
    reader.releaseLock();
  }
}

export async function receiveInquiry(request: Request, db?: D1Database) {
  const origin = request.headers.get("origin");
  if (origin && origin !== new URL(request.url).origin) {
    return reject("Submit the inquiry from this storefront.", 403);
  }
  if (request.headers.get("content-type")?.split(";")[0].trim().toLowerCase() !== "application/json") {
    return reject("Submit the inquiry as JSON.", 415);
  }

  let payload;
  try {
    payload = await readPayload(request);
  } catch (error) {
    return error instanceof RangeError
      ? reject("Your inquiry is too long.", 413)
      : reject("The inquiry could not be read.", 400);
  }
  if (!payload || typeof payload !== "object" || Array.isArray(payload) || payload.website) {
    return reject("Please check your inquiry and try again.", 400);
  }

  const email = typeof payload.email === "string" ? payload.email.trim() : "";
  if (email.length > 254 || !/^[^\s@]+@[^\s@]+\.[^\s@]+$/.test(email) || /[\u0000-\u001f\u007f]/.test(email)) {
    return reject("Enter a valid reply email.", 400);
  }
  const { quantity, requestId } = payload;
  if (!Number.isInteger(quantity) || quantity < 1 || quantity > 99) {
    return reject("Choose a quantity between 1 and 99.", 400);
  }
  const message = payload.message ?? "";
  if (typeof message !== "string" || message.length > 1500) {
    return reject("Keep your message to 1,500 characters or fewer.", 400);
  }
  if (typeof requestId !== "string" || !uuidV4.test(requestId)) {
    return reject("Reopen the form and try again.", 400);
  }
  if (!db) return reject("Inquiries are temporarily unavailable. Try again shortly.", 503);

  try {
    // Identical retries return the original ID. A reused ID with different content returns no row.
    const saved = await db.prepare(`
      INSERT INTO inquiries (request_id, email, quantity, message) VALUES (?, ?, ?, ?)
      ON CONFLICT(request_id) DO UPDATE SET request_id = excluded.request_id
      WHERE inquiries.email = excluded.email AND inquiries.quantity = excluded.quantity
        AND inquiries.message = excluded.message
      RETURNING request_id
    `).bind(requestId, email, quantity, message.trim()).first();
    if (!saved) return reject("Start a new inquiry to submit different details.", 409);
    return Response.json({ ok: true });
  } catch {
    return reject("Your inquiry could not be saved. Please try again.", 503);
  }
}
