import { env } from "cloudflare:workers";
import { receiveInquiry } from "../../../lib/receive-inquiry";

export function POST(request: Request) {
  return receiveInquiry(request, env.DB);
}
