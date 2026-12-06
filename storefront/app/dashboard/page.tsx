import { env } from "cloudflare:workers";
import { redirect } from "next/navigation";
import { getChatGPTUser } from "../chatgpt-auth";
import { AccountFrame, RequestStatus, dateLabel, orderRef } from "../../components/customer/views";
import { UNIT_PRICE_CENTS, formatUSD } from "../../lib/product";
import { listOrders } from "../../lib/customer-store";

export const dynamic = "force-dynamic";
export const metadata = { title: "Your dashboard" };

export default async function Dashboard() {
  const user = await getChatGPTUser();
  if (!user) redirect("/sign-in?next=%2Fdashboard");
  if (!env.DB) throw new Error("Availability requests are temporarily unavailable.");
  const orders = await listOrders(env.DB, user.userId);

  return <AccountFrame active="orders" title="Your dashboard">
    <section className="cust-panel">
      <div className="cust-panel-head"><h2>Availability requests</h2>{orders.length > 0 && <a className="cust-quiet-btn" href="/">View CalculatorGPT</a>}</div>
      {orders.length ? <ul className="cust-orders">
        {orders.map(order => <li key={order.id}>
          <a className="cust-order-row" href={"/orders/" + encodeURIComponent(order.id)} aria-label={`View CalculatorGPT availability request ${orderRef(order.id)}`}>
            <span className="cust-row-main"><strong>CalculatorGPT</strong><small>#{orderRef(order.id)} · {dateLabel(order.createdAt)}</small></span>
            <span className="cust-row-price">{formatUSD(order.unitPriceCents * order.quantity)}<small>Qty {order.quantity}</small></span>
            <RequestStatus order={order} /><span className="cust-detail-link">View details</span>
          </a>
        </li>)}
      </ul> : <div className="cust-empty">
        <img src="/assets/screens/menu-device.webp" alt="" />
        <div><h3>No requests yet</h3><p>You can ask about availability before buying a CalculatorGPT. The listed price is {formatUSD(UNIT_PRICE_CENTS)} per unit.</p>
          <a className="cust-btn" href="/">View CalculatorGPT</a>
        </div>
      </div>}
    </section>
  </AccountFrame>;
}
