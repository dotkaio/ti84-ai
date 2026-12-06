import { env } from "cloudflare:workers";
import { notFound, redirect } from "next/navigation";
import { getChatGPTUser } from "../../chatgpt-auth";
import { AccountFrame, RequestStatus, dateLabel, orderRef } from "../../../components/customer/views";
import { formatUSD, fulfillmentLabel } from "../../../lib/product";
import { customerEntryPath } from "../../../lib/customer-navigation";
import { getOrder } from "../../../lib/customer-store";

export const dynamic = "force-dynamic";
export const metadata = { title: "Availability request" };

export default async function OrderPage({ params }: { params: Promise<{ id: string }> }) {
  const user = await getChatGPTUser();
  const { id } = await params;
  if (!user) redirect(customerEntryPath("/sign-in", "/orders/" + id));
  if (!env.DB) throw new Error("Availability requests are temporarily unavailable.");
  const order = await getOrder(env.DB, user.userId, id);
  if (!order) notFound();
  return <AccountFrame active="orders" title={`Request #${orderRef(order.id)}`}>
    <div className="cust-receipt-layout">
      <section className="cust-panel cust-receipt">
        <div className="cust-panel-head"><h2>Availability request</h2><RequestStatus order={order}/></div>
        <div className="cust-receipt-product">
          <img src="/assets/screens/menu-device.webp" alt="" />
          <div><h3>CalculatorGPT</h3><p>TI-84 Plus CE Python</p></div>
        </div>
        <dl className="cust-values">
          <div><dt>Submitted</dt><dd>{dateLabel(order.createdAt)} UTC</dd></div>
          <div><dt>Quantity requested</dt><dd>{order.quantity}</dd></div>
          <div><dt>Listed price per unit</dt><dd>{formatUSD(order.unitPriceCents)} USD</dd></div>
          <div className="cust-total"><dt>Estimated product total</dt><dd>{formatUSD(order.unitPriceCents * order.quantity)} USD</dd></div>
        </dl>
      </section>
      <aside className="cust-timing">
        <h2>Delivery after confirmation</h2><p className="cust-estimate">{fulfillmentLabel(order.deliveryDays)}</p>
        <p>If you buy a calculator, the delivery estimate starts when the order is confirmed.</p>
        <a className="cust-text-link" href="/dashboard">Back to dashboard</a>
      </aside>
    </div>
  </AccountFrame>;
}
