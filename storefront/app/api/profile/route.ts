import { env } from "cloudflare:workers";
import { getChatGPTUser } from "../../chatgpt-auth";
import { receiveCustomerPost } from "../../../lib/customer-store";

export async function POST(request: Request) {
  const user = await getChatGPTUser();
  return receiveCustomerPost("profile", request, user, env.DB);
}
