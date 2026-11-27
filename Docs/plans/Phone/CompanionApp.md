# Phone — Real Android Companion App (`Apps/TricityCompanion/`)

- Independently compilable & tested Flutter application (`lib/{core,auth,pairing,contacts,calls,messages,map,profile,settings}/`) connecting to `TricityGateway` over HTTPS/WSS + LiveKit WebRTC voice rooms.
- Enables: Game↔Game, Game↔Companion, Companion↔Companion (authorized accounts only), PC↔Phone active call handoff via short-lived handoff token (disabling PC mic capture once mobile joins to prevent echo, with rollback on failure), and calling authorized fictional AI NPCs.
