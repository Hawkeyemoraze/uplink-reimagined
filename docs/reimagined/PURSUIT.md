# Trace pursuit

The trace walks the bounce route hop by hop (vanilla). ReImagined scales each hop's seconds by
`RiPursuitFactor` (`reimagined/pursuit/pursuitrules.cpp`), applied in `Player::TimeToTrace`:

- **Heat tier** (feds): tiers 0-1 never speed a trace up (fair pacing for paid jobs). Tier 2-5 take 5% off per tier step, and
  each running security system on the tracing target takes another 5%.
- **Gateway CPU**: a faster CPU adds up to 40% time per hop (log2 scaling above 60 MHz).
- **Compromised hops**: as the trace advances at tier 2+, the next hop may be compromised (5% per tier, never your own nodes
  or the gateway). A compromised hop is passed in 35% of the time.
- The factor is clamped to 0.5 .. 1.6.

**Target responses** happen once, when the trace is half done, with a chance rising with heat tier and security:
tip-off (feds heat up), reroute (a hop goes offline: bounce Reroute button), lockout (dropped after 20 seconds, tier 3+).

The state is saved in the `PURSUIT.state` extension block (v1): compromised hops, whether the target responded, the last response. The original login always drops the connection, so a trace cannot resume after a load. If a trace was over halfway when saved, the load costs a feds tip-off (heat) once. Bot: `trace` shows `saved_progress`, `saved_hops` and `penalty_pending` while disconnected. Bot commands: `BOT.md`. Smoke mode: `pursuit`.
