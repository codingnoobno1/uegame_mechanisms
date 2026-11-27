# Phone — AI NPC Voice Calling Architecture (Milestone C14)

- Pipeline: `Mic → LiveKit WebRTC → VAD → STT/Realtime Adapter → NPC Dialogue Engine (Character Persona + Mission Context) → TTS → Player`.
- **Strict Security & Honesty:** All AI keys live **exclusively** on `Servers/TricityGateway` (never in Unreal or Flutter). Provider-agnostic `DialogueProvider` interface starts with 1 fictional NPC (`npc_rohan_pg` — Sector 82A PG Caretaker) with a deterministic offline/scripted fallback and a validated game-action allowlist (AI can never run arbitrary server commands). End-to-end latency is measured per call rather than promised upfront.
