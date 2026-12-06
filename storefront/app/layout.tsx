import type { Metadata } from "next";
import "./globals.css";

export const metadata: Metadata = {
  icons: { icon: "/favicon.svg" },
  title: "CalculatorGPT | Camera-equipped graphing calculator",
  description: "Explore the CalculatorGPT hardware prototype, inspect the camera and display, and ask about pricing and availability.",
  applicationName: "CalculatorGPT",
  openGraph: {
    title: "CalculatorGPT",
    description: "A camera-equipped graphing calculator prototype.",
    type: "website",
  },
};

export default function RootLayout({ children }: Readonly<{ children: React.ReactNode }>) {
  return <html lang="en"><body>{children}</body></html>;
}
