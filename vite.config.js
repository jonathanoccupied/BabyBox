import { cloudflare } from "@cloudflare/vite-plugin";
import { defineConfig } from "vite";

export default defineConfig({
  server: { host: "127.0.0.1", fs: { deny: ["**/.env*", "**/.dev.vars*", "**/*.{crt,pem,key}", "**/.git/**", "**/build-local/**", "**/.codex-runs/**", "**/private/**", "**/dev.conf"] } },
  publicDir: false,
  plugins: [
    cloudflare(),
    {
      name: "babybox-privacy",
      generateBundle() {
        this.emitFile({ type: "asset", fileName: "_headers", source:
          "/*\n  X-Content-Type-Options: nosniff\n  Referrer-Policy: no-referrer\n" +
          "  Permissions-Policy: geolocation=(), camera=(), microphone=()\n" +
          "  Content-Security-Policy: default-src 'none'; script-src 'self'; style-src 'self'; " +
          "img-src 'self' blob: data:; media-src blob:; connect-src 'none'; " +
          "frame-ancestors 'none'; base-uri 'none'; form-action 'none'\n" });
      }
    }
  ]
});
