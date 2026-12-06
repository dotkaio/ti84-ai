import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { DatabaseSync } from "node:sqlite";
import test from "node:test";
import { getOrder, getProfile, listOrders, receiveCustomerPost } from "../lib/customer-store.ts";

const alex = { userId: "owner-a", email: "alex@example.test" };
const sam = { userId: "owner-b", email: "sam@example.test" };
const data = { requestId: "71217a8d-181d-4ab6-8b5e-08018dde96fe", quantity: 2 };

function fixture() {
  const sqlite = new DatabaseSync(":memory:");
  for (const file of ["0000_calculator_inquiries.sql", "0001_customer_orders.sql"]) {
    sqlite.exec(readFileSync(new URL(`../drizzle/${file}`, import.meta.url), "utf8"));
  }
  return {
    sqlite,
    db: {
      prepare(sql) {
        const statement = sqlite.prepare(sql);
        return {
          bind(...args) {
            return {
              first: async () => statement.get(...args) ?? null,
              all: async () => ({ results: statement.all(...args) }),
              run: async () => statement.run(...args),
            };
          },
        };
      },
    },
  };
}

function post(kind, body, user, db, headers = {}) {
  return receiveCustomerPost(kind, new Request("https://shop.example.test/api/form", {
    method: "POST", body: JSON.stringify(body), headers: { "Content-Type": "application/json", ...headers },
  }), user, db);
}

test("scoped request keys are atomic, retries preserve terms, and detail queries isolate owners", async () => {
  const { db, sqlite } = fixture();
  const forged = { ...data, unitPriceCents: 1, userId: sam.userId, contactEmail: sam.email, deliveryDays: 1, status: "paid" };
  const replies = await Promise.all([post("order", forged, alex, db), post("order", data, alex, db)]);
  assert.deepEqual(replies.map(r => r.status).sort(), [200, 201]);
  const receipts = await Promise.all(replies.map(r => r.json()));
  assert.deepEqual(receipts[0], receipts[1]);
  const { id } = receipts[0];
  const row = await getOrder(db, alex.userId, id);
  assert.deepEqual({ ...row, createdAt: undefined }, {
    id, quantity: 2, unitPriceCents: 49900, deliveryDays: 14, status: "requested", createdAt: undefined,
  });
  assert.equal(new Date(row.createdAt).toISOString(), row.createdAt);
  assert.equal(sqlite.prepare("SELECT contact_email FROM order_requests WHERE id=?").get(id).contact_email, alex.email);
  assert.equal(await getOrder(db, sam.userId, id), null);
  assert.deepEqual(await listOrders(db, sam.userId), []);
  assert.equal((await post("order", { ...data, quantity: 4 }, alex, db)).status, 409);
  assert.equal((await getOrder(db, alex.userId, id)).quantity, 2);

  // A historical price and verified contact remain unchanged when a client retries later.
  sqlite.prepare("UPDATE order_requests SET unit_price_cents = ? WHERE id = ?").run(45000, id);
  const retry = await post("order", data, { ...alex, email: "updated@example.test" }, db);
  assert.equal(retry.status, 200);
  assert.equal((await getOrder(db, alex.userId, id)).unitPriceCents, 45000);
  assert.equal(sqlite.prepare("SELECT contact_email FROM order_requests WHERE id=?").get(id).contact_email, alex.email);
  const separate = await post("order", data, sam, db);
  assert.equal(separate.status, 201);
  assert.notEqual((await separate.json()).id, id);
  assert.equal((await listOrders(db, alex.userId)).length, 1);
  assert.equal(sqlite.prepare("SELECT COUNT(*) AS n FROM inquiries").get().n, 0);
});

test("profiles are scoped by identity and can be updated or reset", async () => {
  const { db } = fixture();
  assert.equal((await post("profile", { displayName: "  A.  ", userId: sam.userId }, alex, db)).status, 200);
  assert.equal((await getProfile(db, alex.userId)).displayName, "A.");
  assert.equal(await getProfile(db, sam.userId), null);
  await post("profile", { displayName: "Alex" }, alex, db);
  assert.equal((await getProfile(db, alex.userId)).displayName, "Alex");
  assert.equal((await post("profile", { displayName: "   " }, alex, db)).status, 200);
  assert.equal((await getProfile(db, alex.userId)).displayName, "");
  await post("profile", { displayName: "" }, sam, db);
  assert.equal((await getProfile(db, sam.userId)).displayName, "");
});

test("both endpoints authenticate first, bound inputs and return storage failures as failures", async () => {
  for (const [kind, payload] of [["order", data], ["profile", { displayName: "Alex" }]]) {
    assert.equal((await post(kind, payload, null, undefined, { origin: "https://wrong.example.test" })).status, 401);
    assert.equal((await post(kind, payload, alex, undefined, { origin: "https://wrong.example.test" })).status, 403);
    assert.equal((await post(kind, payload, alex, undefined, { "content-type": "text/plain" })).status, 415);
    assert.equal((await post(kind, { data: "x".repeat(4096) }, alex, undefined)).status, 413);
    assert.equal((await post(kind, payload, alex, undefined)).status, 503);
  }
  for (const quantity of [0, 100, 1.5, "2"]) {
    assert.equal((await post("order", { ...data, quantity }, alex, undefined)).status, 400);
  }
  assert.equal((await post("order", { ...data, requestId: "wrong" }, alex, undefined)).status, 400);
  assert.equal((await post("profile", { displayName: "x".repeat(81) }, alex, undefined)).status, 400);
});
