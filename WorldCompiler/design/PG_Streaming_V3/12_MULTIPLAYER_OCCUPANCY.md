# 12 · Multiplayer occupancy

Server-authoritative: occupancy (pawn inside `OccupancyBoundsLocal`), aperture/door states, mission retain requests.
Visual streaming is per client: a client's streamer uses only its local camera (+ velocity), so client A in PG1 and client C in PG2
each stream their own interior. On the server every player pawn is a demand point (`ComputeDemand`: local controllers → camera,
remote controllers → pawn), so collision and gameplay actors stay loaded for any occupant. A client's visual state never decides
server availability. (The previous code used `GetFirstPlayerController()` only — a dedicated server never loaded interiors.)
Player A inside sees Player B outside through the window because both are in the same world; normal network relevancy applies.
Test H (doc 14) runs a listen server + one client on LAN (`TricitySessionSubsystem` reports LAN/Null READY; EOS not configured).
