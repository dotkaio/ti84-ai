import "./globals.css";

export const metadata = {
  title: "CalculatorGPT | Camera-equipped graphing calculator",
  description: "Explore the CalculatorGPT hardware prototype, inspect the camera and display, and ask about pricing and availability.",
  applicationName: "CalculatorGPT",
  openGraph: {
    title: "CalculatorGPT",
    description: "A camera-equipped graphing calculator prototype.",
    type: "website",
  },
};

export default function RootLayout({ children }) {
  return <html lang="en"><body>{children}</body></html>;
}
