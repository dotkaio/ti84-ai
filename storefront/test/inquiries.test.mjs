import { test } from "node:test";
import assert from "node:assert/strict";
import { receiveInquiry } from "../lib/inquiries.mjs";

const url = "https://calculatorgpt.example/api/inquiries";
const input = { email: "customer@example.org", quantity: 2, message: "Kit availability?", requestId: "aaf8e359-dec2-447c-afb6-c113b8414c26" };

function request(payload = input, headers = {}) {
  return new Request(url, { method: "POST", headers: { "content-type": "application/json", ...headers }, body: JSON.stringify(payload) });
}
function privateStore() {
  const rows = new Map();
  return {
    rows,
    async put(path, body, options) {
      assert.deepEqual(options, { access: "private", addRandomSuffix: false, allowOverwrite: false, contentType: "application/json" });
      if (rows.has(path)) throw Error("Already stored");
      rows.set(path, body);
    },
    async get(path, options) {
      assert.deepEqual(options, { access: "private", useCache: false });
      return rows.has(path) ? { statusCode: 200, stream: new Response(rows.get(path)).body } : null;
    },
  };
}

test("records a private inquiry once across concurrent retries", async () => {
  const store = privateStore();
  const sends = await Promise.all([receiveInquiry(request(), store), receiveInquiry(request(), store)]);
  assert.deepEqual(sends.map(r => r.status).sort(), [200, 201]);
  for (const reply of sends) assert.deepEqual(await reply.json(), { ok: true });
  assert.equal(store.rows.size, 1);
  const row = JSON.parse(store.rows.get(`inquiries/${input.requestId}.json`));
  assert.deepEqual(row, { ...input, createdAt: row.createdAt, product: "CalculatorGPT" });
  assert.ok(Number.isFinite(Date.parse(row.createdAt)));
  const conflict = await receiveInquiry(request({ ...input, message: "Changed" }), store);
  assert.equal(conflict.status, 409);
  assert.equal(JSON.parse([...store.rows.values()][0]).message, input.message);
});

test("confirms a committed write after a lost storage response; fails closed when storage is unavailable", async () => {
  const store = privateStore();
  const save = store.put;
  store.put = async (...args) => { await save(...args); throw Error("Timed out"); };
  assert.equal((await receiveInquiry(request(), store)).status, 200);
  const unavailable = {
    put() { throw Error("internal-storage-detail"); },
    get() { throw Error("internal-storage-detail"); },
  };
  const response = await receiveInquiry(request(), unavailable);
  assert.equal(response.status, 503);
  assert.doesNotMatch(await response.text(), /internal-storage-detail|customer@/);
});

test("rejects invalid requests before storage", async () => {
  const store = privateStore();
  for (const changes of [{ quantity: 0 }, { quantity: "2" }, { message: 45 }, { email: "bad" }, { requestId: "../file" }, { website: "filled" }]) {
    assert.equal((await receiveInquiry(request({ ...input, ...changes }), store)).status, 400);
  }
  assert.equal((await receiveInquiry(request(input, { origin: "https://other.example" }), store)).status, 403);
  assert.equal((await receiveInquiry(request(input, { "content-type": "text/plain" }), store)).status, 415);
  assert.equal((await receiveInquiry(request({ ...input, message: "a".repeat(17_000) }), store)).status, 413);
  assert.equal(store.rows.size, 0);
});
