const maxBytes = 16_384;
const uuid = /^[\da-f]{8}-[\da-f]{4}-4[\da-f]{3}-[89ab][\da-f]{3}-[\da-f]{12}$/i;
const emailAddress = /^[^\s@]+@[^\s@]+\.[^\s@]+$/;

function reply(status, message) {
  return Response.json(message ? { error: message } : { ok: true }, {
    status, headers: { "Cache-Control": "no-store" },
  });
}

async function readJson(request) {
  if (!request.body) throw new SyntaxError();
  const reader = request.body.getReader();
  const decoder = new TextDecoder("utf-8", { fatal: true });
  let size = 0;
  let text = "";
  try {
    while (true) {
      const { done, value } = await reader.read();
      if (done) break;
      size += value.byteLength;
      if (size > maxBytes) {
        await reader.cancel();
        throw new RangeError();
      }
      text += decoder.decode(value, { stream: true });
    }
    return JSON.parse(text + decoder.decode());
  } finally {
    reader.releaseLock();
  }
}

export async function receiveInquiry(request, storage) {
  const origin = request.headers.get("origin");
  if (origin && origin !== new URL(request.url).origin) {
    return reply(403, "Send your inquiry from the CalculatorGPT storefront.");
  }
  if (request.headers.get("content-type")?.split(";")[0].trim().toLowerCase() !== "application/json") {
    return reply(415, "Send the inquiry as JSON.");
  }

  let input;
  try {
    input = await readJson(request);
  } catch (error) {
    return error instanceof RangeError ? reply(413, "Your inquiry is too long.") : reply(400, "The inquiry could not be read.");
  }
  if (!input || typeof input !== "object" || Array.isArray(input) || input.website) {
    return reply(400, "Check your inquiry and try again.");
  }
  const email = typeof input.email === "string" ? input.email.trim() : "";
  const quantity = input.quantity;
  const message = input.message ?? "";
  if (email.length > 254 || !emailAddress.test(email) || /[\u0000-\u001f\u007f]/.test(email)) {
    return reply(400, "Enter a valid reply email.");
  }
  if (!Number.isInteger(quantity) || quantity < 1 || quantity > 99) {
    return reply(400, "Choose a quantity between 1 and 99.");
  }
  if (typeof message !== "string" || message.length > 1500) {
    return reply(400, "Keep your message to 1,500 characters or fewer.");
  }
  if (typeof input.requestId !== "string" || !uuid.test(input.requestId)) {
    return reply(400, "Reopen the inquiry form and try again.");
  }

  const details = { email, quantity, message: message.trim() };
  const requestId = input.requestId.toLowerCase();
  const path = `inquiries/${requestId}.json`;
  const record = { requestId, product: "CalculatorGPT", ...details, createdAt: new Date().toISOString() };
  try {
    await storage.put(path, JSON.stringify(record), {
      access: "private", addRandomSuffix: false, allowOverwrite: false, contentType: "application/json",
    });
    return reply(201);
  } catch {
    // A failed response can mean a duplicate key or a committed write whose response was lost.
    // Read the immutable record before confirming any retry.
    try {
      const existing = await storage.get(path, { access: "private", useCache: false });
      if (existing?.statusCode === 200 && existing.stream) {
        const saved = await new Response(existing.stream).json();
        if (saved.requestId === requestId && saved.email === details.email && saved.quantity === details.quantity && saved.message === details.message) {
          return reply(200);
        }
        return reply(409, "Start a new inquiry to send different details.");
      }
    } catch {
      // Storage details can contain sensitive information and must stay out of the response.
    }
    return reply(503, "Your inquiry could not be saved. Please try again.");
  }
}
