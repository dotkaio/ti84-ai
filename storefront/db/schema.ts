import { sql } from "drizzle-orm";
import { index, integer, sqliteTable, text, uniqueIndex } from "drizzle-orm/sqlite-core";

export const inquiries = sqliteTable("inquiries", {
  requestId: text("request_id").primaryKey(),
  email: text("email").notNull(),
  quantity: integer("quantity").notNull(),
  message: text("message").notNull().default(""),
  createdAt: text("created_at").notNull().default(sql`CURRENT_TIMESTAMP`),
});

export const customerProfiles = sqliteTable("customer_profiles", {
  userId: text("user_id").primaryKey(),
  displayName: text("display_name").notNull(),
});

export const orderRequests = sqliteTable("order_requests", {
  id: text("id").primaryKey(),
  userId: text("user_id").notNull(),
  requestId: text("request_id").notNull(),
  contactEmail: text("contact_email").notNull(),
  quantity: integer("quantity").notNull(),
  unitPriceCents: integer("unit_price_cents").notNull(),
  deliveryDays: integer("delivery_days").notNull(),
  status: text("status", { enum: ["requested"] }).notNull().default("requested"),
  createdAt: text("created_at").notNull().default(sql`(strftime('%Y-%m-%dT%H:%M:%fZ', 'now'))`),
}, (table) => [
  uniqueIndex("order_requests_owner_request").on(table.userId, table.requestId),
  index("order_requests_owner_date").on(table.userId, table.createdAt, table.id),
]);
