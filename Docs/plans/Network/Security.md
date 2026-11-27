# Network — Privacy, Rate Limiting & Abuse Controls

- Explicit OS microphone permission & persistent in-HUD live mic indicator; **recording disabled by default**.
- Never claims End-to-End Encryption (E2EE) unless verified across every participating LiveKit client (standard transport is TLS + DTLS-SRTP to SFU).
- Enforces token-bucket per-IP/user rate limits, contact-authorization checks, user blocking, abuse reporting, session expiry, device revocation, and call-spam cooldowns.
