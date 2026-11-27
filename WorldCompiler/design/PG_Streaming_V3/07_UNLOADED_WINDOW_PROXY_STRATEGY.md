# 07 · Unloaded-window proxy strategy

Problem: with the interior unloaded, clear glass would show the primer walls of an empty shell.
| Option (UE 5.3) | Cost | Look | Decision |
|---|---|---|---|
| proxy card 0.25 m behind each window (curtain / room-silhouette texture, faint emissive at night) | one HISM instance per window, one shared material | good at road distance | **chosen** |
| parallax / interior-cubemap material on the glass | shader cost on every window, extra permutations | best | later, premium only |
| swap opaque ↔ clear glass on load | material change on the exterior mesh = touches package A | simple | rejected |
Hand-off: proxies live in the persistent world beside the exterior (one `ATricityPropInstancer` proxy actor per building); the streamer
hides them at `Ready` (`WindowProxyActors`, `bDisableProxyWhenInteriorReady`) and shows them again at `UnloadRequested`.
They sit behind where the curtain package (D) places real curtains, so the swap reads as curtain → room without a colour pop.
Proxies are not HLOD sources (far HLOD uses the opaque façade atlas).
