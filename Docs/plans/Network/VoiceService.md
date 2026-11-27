# Network — WebRTC Media Transport (LiveKit + Optional Coturn)

- **Hard Rule:** Continuous raw microphone audio is **NEVER** sent over REST endpoints.
- `POST /v1/calls/{id}/media-token` mints a short-lived (`5 min`) LiveKit room-scoped JWT only for authorized call participants; media flows peer/SFU over encrypted WebRTC (`DTLS-SRTP`) via LiveKit + optional Coturn relay (`Servers/TricityGateway/docker-compose.yml`).
