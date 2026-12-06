import { DELIVERY_DAYS, MAX_QUANTITY, UNIT_PRICE_CENTS } from "./product.ts";

export type CustomerProfile = { displayName: string };
export type CustomerOrder = {
  id: string;
  quantity: number;
  unitPriceCents: number;
  deliveryDays: number;
  status: "requested";
  createdAt: string;
};

type Database = D1Database | undefined;
type Identity = { userId: string; email: string };
type Submission = "order" | "profile";

const orderFields = "id, quantity, unit_price_cents AS unitPriceCents, delivery_days AS deliveryDays, status, created_at AS createdAt";
const uuidV4 = /^[\da-f]{8}-[\da-f]{4}-4[\da-f]{3}-[89ab][\da-f]{3}-[\da-f]{12}$/i;

function database(db: Database) {
  if (!db) throw new Error("Customer database unavailable.");
  return db;
}

export function getProfile(db: Database, userId: string) {
  return database(db).prepare(
    "SELECT display_name AS displayName FROM customer_profiles WHERE user_id = ?"
  ).bind(userId).first<CustomerProfile>();
}

export async function saveProfile(db: Database, userId: string, displayName: string) {
  const name = displayName.trim();
  await database(db).prepare(`
    INSERT INTO customer_profiles (user_id, display_name) VALUES (?, ?)
    ON CONFLICT(user_id) DO UPDATE SET display_name = excluded.display_name
  `).bind(userId, name).run();
}

export async function listOrders(db: Database, userId: string): Promise<CustomerOrder[]> {
  const rows = await database(db).prepare(`
    SELECT ${orderFields} FROM order_requests WHERE user_id = ?
    ORDER BY created_at DESC, id DESC
  `).bind(userId).all<CustomerOrder>();
  return rows.results;
}

export function getOrder(db: Database, userId: string, id: string) {
  return database(db).prepare(`
    SELECT ${orderFields} FROM order_requests WHERE user_id = ? AND id = ?
  `).bind(userId, id).first<CustomerOrder>();
}

function reply(body: Record<string, string | boolean>, status: number) {
  return Response.json(body, { status, headers: { "Cache-Control": "private, no-store" } });
}

async function readObject(request: Request): Promise<Record<string, unknown>> {
  const reader = request.body?.getReader();
  if (!reader) throw new SyntaxError();
  const decoder = new TextDecoder("utf-8", { fatal: true });
  let text = "";
  let size = 0;
  try {
    while (true) {
      const part = await reader.read();
      if (part.done) break;
      size += part.value.byteLength;
      if (size > 4096) {
        await reader.cancel();
        throw new RangeError();
      }
      text += decoder.decode(part.value, { stream: true });
    }
    const body = JSON.parse(text + decoder.decode());
    if (!body || Array.isArray(body) || typeof body !== "object") throw new SyntaxError();
    return body;
  } finally {
    reader.releaseLock();
  }
}

export async function receiveCustomerPost(kind: Submission, request: Request, user: Identity | null, db: Database) {
  if (!user) return reply({ error: "Sign in to continue." }, 401);
  const origin = request.headers.get("origin");
  if ((origin && origin !== new URL(request.url).origin) || request.headers.get("sec-fetch-site") === "cross-site") {
    return reply({ error: "Submit this form from the storefront." }, 403);
  }
  if (request.headers.get("content-type")?.split(";")[0].trim().toLowerCase() !== "application/json") {
    return reply({ error: "Submit this form as JSON." }, 415);
  }

  let input;
  try {
    input = await readObject(request);
  } catch (error) {
    return error instanceof RangeError
      ? reply({ error: "This submission is too long." }, 413)
      : reply({ error: "The submission could not be read." }, 400);
  }

  try {
    if (kind === "profile") {
      const { displayName } = input;
      if (typeof displayName !== "string" || displayName.length > 80 || /[\u0000-\u001F\u007F]/.test(displayName)) {
        return reply({ error: "Use a display name of up to 80 characters." }, 400);
      }
      await saveProfile(db, user.userId, displayName);
      return reply({ ok: true }, 200);
    }
    const { quantity, requestId } = input;
    if (typeof quantity !== "number" || !Number.isInteger(quantity) || quantity < 1 || quantity > MAX_QUANTITY) {
      return reply({ error: `Choose a quantity from 1 to ${MAX_QUANTITY}.` }, 400);
    }
    if (typeof requestId !== "string" || !uuidV4.test(requestId)) {
      return reply({ error: "Reopen the order form and try again." }, 400);
    }
    const newId = crypto.randomUUID();
    // A retry preserves the first request's terms, contact details, and timestamp.
    const order = await database(db).prepare(`
      INSERT INTO order_requests (id, user_id, request_id, contact_email, quantity, unit_price_cents, delivery_days)
      VALUES (?, ?, ?, ?, ?, ?, ?)
      ON CONFLICT(user_id, request_id) DO UPDATE SET request_id = excluded.request_id
      WHERE order_requests.quantity = excluded.quantity
      RETURNING id
    `).bind(newId, user.userId, requestId.toLowerCase(), user.email, quantity, UNIT_PRICE_CENTS, DELIVERY_DAYS).first<{ id: string }>();
    if (!order) return reply({ error: "Start a new order request to change the quantity." }, 409);
    return reply({ id: order.id }, order.id === newId ? 201 : 200);
  } catch {
    return reply({ error: "Your changes could not be confirmed. Please try again." }, 503);
  }
}
