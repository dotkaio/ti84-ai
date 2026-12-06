export type CustomerSearchParams = Promise<{ next?: string | string[] }>;

export function customerDestination(value?: string | string[]) {
  if (typeof value !== "string") return "/dashboard";
  if (value === "/account" || /^\/orders\/[a-f0-9]{8}-[a-f0-9]{4}-4[a-f0-9]{3}-[89ab][a-f0-9]{3}-[a-f0-9]{12}$/.test(value)) return value;
  if (value === "/checkout") return "/checkout?quantity=1";
  if (/^\/checkout\?quantity=[1-9]\d?$/.test(value)) return value;
  return "/dashboard";
}

export function customerEntryPath(path: "/sign-in" | "/sign-up", destination: string) {
  return path + "?next=" + encodeURIComponent(customerDestination(destination));
}
