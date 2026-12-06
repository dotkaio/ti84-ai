"use client";

import { useSyncExternalStore } from "react";
import { MAX_QUANTITY } from "./product";

const CART_KEY = "calculatorgpt.cart.quantity";
const CART_EVENT = "calculatorgpt:cart-changed";
let memoryQuantity = 0;

export function readCartQuantity(): number {
  try {
    const stored = window.localStorage.getItem(CART_KEY);
    if (stored === null) return 0;
    const value = Number(stored);
    return Number.isInteger(value) && value > 0 ? Math.min(MAX_QUANTITY, value) : 0;
  } catch {
    return memoryQuantity;
  }
}

export function saveCartQuantity(quantity: number) {
  memoryQuantity = quantity;
  try {
    if (quantity) window.localStorage.setItem(CART_KEY, String(quantity));
    else window.localStorage.removeItem(CART_KEY);
  } catch {
    // The cart still works in this tab when browser storage is unavailable.
  }
  window.dispatchEvent(new Event(CART_EVENT));
}

function subscribe(listener: () => void) {
  const onStorage = (event: StorageEvent) => {
    if (event.key === CART_KEY || event.key === null) listener();
  };
  window.addEventListener("storage", onStorage);
  window.addEventListener("pageshow", listener);
  window.addEventListener(CART_EVENT, listener);
  return () => {
    window.removeEventListener("storage", onStorage);
    window.removeEventListener("pageshow", listener);
    window.removeEventListener(CART_EVENT, listener);
  };
}

export function useCartQuantity(serverQuantity: number | null = null) {
  return useSyncExternalStore(subscribe, readCartQuantity, () => serverQuantity);
}

export function checkoutURL(quantity: number) {
  return `/checkout?quantity=${quantity}`;
}
