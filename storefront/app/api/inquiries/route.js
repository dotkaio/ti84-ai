import { get, put } from "@vercel/blob";
import { receiveInquiry } from "../../../lib/inquiries.mjs";

export const runtime = "nodejs";

export function POST(request) {
  return receiveInquiry(request, { get, put });
}
