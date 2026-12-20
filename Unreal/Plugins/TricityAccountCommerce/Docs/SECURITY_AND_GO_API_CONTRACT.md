# Tricity account, SSO, and commerce security contract

## Threat model

Assume a player can copy, inspect, decompile, patch, and run the UE client under a debugger. Ghidra or DLL extraction can reveal client logic and any secret embedded in the binary. Client checks, obfuscation, and file hashes can raise the cost or provide a tamper signal, but they cannot authorize an account, prove payment, or protect a key shipped in the game.

The UE plugin is a presentation and transport client. The Go service is the authority for identity, catalog prices, orders, payment verification, and entitlements. Never put OAuth client secrets, Razorpay/Paytm keys, webhook secrets, signing private keys, or privileged server tokens in Unreal config, assets, source, or packaged binaries.

## Required service behavior

- Serve the API and account pages over HTTPS. The UE client accepts HTTPS in packaged builds; plain HTTP is allowed only for localhost development builds.
- Authenticate Google and Microsoft users on the first-party account site. Validate OIDC issuer, audience, signature, nonce, state, expiration, and provider subject on the server. Link accounts by stable provider subject, not by an unverified email string.
- Require an explicit approval page for the game sign-in session. Show the same short user code in the browser and in the game to reduce login-CSRF/device-pairing confusion.
- Generate high-entropy session IDs, poll tokens, user codes, access tokens, and payment status tokens with a cryptographic RNG. Store only hashes of one-time/poll tokens server-side. Expire sign-in codes quickly (suggested 5–10 minutes); rate-limit code attempts and polling.
- Issue a short-lived, scoped first-party access token to the game. Store it only in memory in this client; do not log it or save it to disk. Support server revocation and account logout.
- Prices, currency, product availability, ownership, order amount, and entitlement state come from the service database. The game sends `product_id` and an idempotency key only; ignore any client-supplied amount, discount, owner flag, or payment-success claim.
- Create the Razorpay or Paytm order on the server. Verify provider signatures/checksums on the server and verify the final payment with the provider. Process signed webhooks using the exact raw request body, constant-time signature comparison, event deduplication, and an idempotent order state transition. A browser redirect is never proof of payment.
- Grant an entitlement only after the server has verified the provider payment. Make order status read-only to the client; return a short-lived order-scoped `status_token` for polling.
- Keep provider secrets in a managed secret store. Restrict provider keys to the required merchant account and rotate them. Audit admin changes to products and refunds.

## UE client API expected by `UTricityAccountCommerceSubsystem`

Base URL is configured in `DefaultGame.ini` under `[TricityAccountCommerce]` as `ApiBaseUrl`. Do not commit private values; the public API origin is not a secret. The client requires returned browser URLs to have the same HTTPS origin as this base URL.

### Start native sign-in

`POST /v1/auth/native/sessions`

```json
{"provider":"google","client_request_id":"<random-guid>"}
```

Return HTTP 201:

```json
{
  "session_id":"<opaque-id>",
  "poll_token":"<high-entropy-secret>",
  "user_code":"<short-human-check-code>",
  "verification_url":"https://account.example.com/game/authorize/<one-time-code>"
}
```

The website completes provider authentication and explicit approval. The game polls `GET /v1/auth/native/sessions/{session_id}` with `Authorization: Bearer {poll_token}`. Return 202 or 429 while pending, then HTTP 200 with `{"status":"complete","access_token":"<short-lived-first-party-token>","account_name":"..."}`. Revoke/consume the poll token on completion or expiry. Terminal statuses include `denied` and `expired`; never return the provider's access or refresh token to the game.

`POST /v1/auth/sessions/revoke` with the first-party bearer token revokes that session. The client attempts revocation on sign-out when no other request is active, then clears local memory immediately. Sign-in should be required again after the short-lived token expires; add refresh only after designing device-bound, revocable refresh-token handling.

### Catalog

`GET /v1/catalog` with the first-party bearer token returns only products visible to that account:

```json
{"products":[{"product_id":"map_mohali_base","name":"Mohali Base Map","description":"...","currency":"INR","price_minor":10000,"owned":false}]}
```

Prices use integer minor currency units (INR paise). The service must validate product IDs and return prices from its own catalog.

### Create and poll payment order

`POST /v1/payments/orders` with the first-party bearer token:

```json
{"product_id":"map_mohali_base","idempotency_key":"<random-guid>"}
```

Return HTTP 201 with a first-party hosted checkout URL and a read-only, short-lived status token:

```json
{"order_id":"<opaque-id>","checkout_url":"https://account.example.com/checkout/<opaque-id>","status_token":"<order-scoped-secret>"}
```

The server calculates amount/currency and creates the gateway order. The hosted page handles Paytm/Razorpay. The game polls `GET /v1/payments/orders/{order_id}` with the status token; return `pending` until server-side provider verification is complete, then one of `paid`, `failed`, `refunded`, or `expired`. The token cannot create orders, change state, or query another order. A `paid` response is safe only after the webhook/provider verification transaction has atomically updated the order and entitlement.

## What this does and does not protect

This architecture keeps extracted DLLs from minting valid purchases or changing server-owned entitlements. It does not make the client unextractable or impossible to patch. If gameplay later becomes competitive or multiplayer, make movement, inventory, rewards, and other valuable actions server-authoritative; add rate limits, replay protection, anomaly detection, signed update manifests, and ban review. Use a reputable anti-cheat only if the online threat and support/privacy cost justify it. Avoid writing a custom kernel driver.

## Project state

The UE native client is implemented in `Plugins/TricityAccountCommerce`. A loopback-only Go mock now lives in `WorldCompiler/integrations/local_account_mock`; it has one dummy account and simulated checkout only. The real Go account service, Google/Microsoft provider configuration, and Paytm/Razorpay merchant adapters and credentials are still absent. `DefaultGame.ini` points to the local mock for Development; the client rejects plain HTTP in Shipping builds. Never use the mock's simulated `paid` status as production proof.
