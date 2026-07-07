# Still — Free Noise Suppressor — Design Spec

**Date:** 2026-07-07
**Status:** Approved concept, pending user spec review
**Product:** Still by Carbonated Audio — free, email-gated noise suppressor plugin for vocal/voice recordings

---

## 1. Purpose & strategy

Still is Carbonated Audio's first free plugin and the lead magnet the funnel currently lacks (2026-07-06 Baby Audio benchmark identified this gap). Goals, in order:

1. **Build the email list.** Download is free but email-gated; every download is a lead for future paid launches.
2. **Brand reach.** A genuinely useful freebie is the strongest KVR/Reddit/press story CA has ("indie dev hand-codes a free one-dial noise suppressor").
3. **Funnel entry.** Post-download email sequence introduces the paid family (Carbonator, De-Sipper, On Tap, Pour, FIZZFUEL).

**Market position (research 2026-07-07):** a free, one-control, adaptive, zero-latency noise suppressor does not exist. Bertom Denoiser Classic (free) is a 7-slider engineer tool; the one-knob products (Waves, Supertone) are paid; the loved freebies (GOYO, Accusonus ERA) rug-pulled their users. Positioning line: **"Free forever. No account. No rug-pull."**

**Marketing language constraint:** never name NS1/Waves/competitor trademarks in copy (standing CA policy). Use "single-dial adaptive noise suppression."

## 2. Name

**Still** — still water = no bubbles = no noise; inverts the fizzy CA brand family on purpose.

Clearance (2026-07-07, TMview/USPTO/EUIPO + KVR/PB/web sweep): no audio software product or registered audio-software mark "STILL" in US or EU. Watch items: pending US app "STILL MODE" (Daisy Audio, hardware-side DSP, unexamined) and Stillwell Audio (surname brand, common-law). Mitigations:
- Always present as **"Still by Carbonated Audio"** in page titles, installer names, store listings, bundle IDs.
- **Never file for trademark registration** on this name without counsel.

## 3. Product definition

### Controls (complete list — nothing else in v1)

| Control | Range | Behavior |
|---|---|---|
| **SUPPRESS** (main dial) | 0–100, default 55 | Maps to global threshold offset + max attenuation depth across all bands. Attenuation hard-capped at ~20 dB — conservative ceiling is the artifact-free guarantee. |
| **OUTPUT** (trim) | ±12 dB, default 0 | Clean output gain after suppression. |
| **Δ NOISE** (toggle) | on/off | Delta monitoring: outputs only what the engine is removing, so users verify no voice is being eaten. |

No learn step. No presets menu in v1 (adaptive engine makes them meaningless). Bypass via host only (no GUI bypass button — matches the approved mockup).

### GUI (Concept B — "The Dial", approved 2026-07-07)

Reference mockup: `docs/superpowers/specs/assets/` + artifact "Still — GUI concepts" (Concept B refined, label `name-cleared`).

- **Size:** 620×400 logical px, resizable via `zoom` (JUCE 8 WebView gotcha: use `zoom`, not `transform: scale`).
- **Header:** STILL wordmark (last two letters teal), "Carbonated Audio · Noise Suppressor".
- **Main area:** full-bleed scrolling waveform canvas of the input signal. Teal = kept signal; amber ghost bands = removed noise, drawn peeling away above/below the kept signal. Visual calms as suppression rises.
- **Center:** 170 px SUPPRESS dial over the waveform. Outer teal arc = setting; inner amber arc = live gain reduction (the control doubles as the meter). Numeric value in center. Vertical drag; double-click resets to default.
- **Footer:** GR numeric readout (dB), Δ NOISE toggle button, OUTPUT mini-dial with dB readout.
- **Δ engaged state:** waveform shows removed noise at full amber opacity, kept signal ghosted; Δ button fills teal.
- **Palette:** ink `#07101a`, panel gradient `#0c161e→#081019`, signal teal `#6fc7bc`, removed-noise amber `#c98a4e`, text `#dcebee`, muted `#7fa3ad`. Single dark theme (plugin UI).
- **Type:** Optima/Candara-class display for wordmark, system UI for labels, monospace tabular for readouts. (Final shipped fonts bundled in the WebView, not system-dependent.)

## 4. DSP architecture

**Adaptive multiband downward expansion** — time-domain, zero added latency, no FFT (the "underwater warble" artifact of spectral subtraction is impossible by construction).

- **Band split:** 8 bands (tune count during development only if listening tests demand it). Preferred topology: parallel dynamic-EQ-style bells (no phase shift when idle); fallback: Linkwitz-Riley crossovers. Fewer/wider bands below 500 Hz; gentler ratios in 2–5 kHz presence/sibilance region (voice-preservation voicing).
- **Noise-floor estimation:** per-band minimum-statistics envelope follower running continuously — this is the "no learn step" adaptivity. Slow rise, fast track-down.
- **Expansion:** per-band downward expander with threshold = estimated floor + offset from SUPPRESS. Max attenuation depth also scales with SUPPRESS, hard cap ~20 dB.
- **Δ path:** output = input − processed (or per-band attenuation-only sum), giving exactly the removed material.
- **Performance targets:** zero reported latency; CPU comparable to De-Sipper; no allocation/locks on audio thread; denormal-safe.
- **GUI feed:** lock-free FIFO pushing per-block envelope + GR values to the WebView at ~30 Hz for the waveform/arc rendering.

Explicit non-goals for v1: ML/neural processing, FFT "deep clean" mode (possible v2), broadband gate mode, sidechain input.

## 5. Tech stack & project structure

- **Framework:** JUCE 8, CMake, same toolchain as De-Sipper/On Tap.
- **GUI:** React + JUCE 8 WebView using the Tonic v2 template at `/Volumes/SODA BACKUP/CARBONATED AUDIO VAULT/Tonic/v2-webview/` (build with `-DBUILD_WEBVIEW=ON`; observe the 4 documented JUCE-8 WebView gotchas). Waveform + dials rendered on canvas.
- **Formats:** VST3 + AU + AAX, macOS (universal) + Windows (CI, same pattern as De-Sipper/Carbonator).
- **Codes:** mfr `CbAu`, plugin code `Stil`, bundle ID `com.carbonatedaudio.still`.
- **Repo:** `~/Desktop/Still/` (git; GitHub remote `mixedbysoda-stack/still` when scaffolded).
- **Licensing:** free product — no license keys, no demo build variant. AAX still requires PACE signing: follow Shipping Playbook (pre-sign unwrapped `.aaxplugin` before PACE/musedrm wrap, then wrap, re-sign, notarize). PACE signing itself is human-gated per autonomy policy.
- **Installer:** `productbuild --distribution` with sidebar (CA standard), notarized. Windows EXE via CI.

## 6. Distribution & funnel

- **Landing page:** `/still` on carbonatedaudio.com (repo `mixedbysoda-stack/carbonator-website`), still-water visual identity (calm inversion of the fizzy family pages). Deploy = push to GitHub→Netlify (never `npx netlify deploy --prod`).
- **Email gate:** email form → existing Netlify functions + Resend backend → branded delivery email (support template variant) containing download links. Add `still` to the `config.js` PRODUCTS registry as a $0 product; no Stripe involvement.
- **Suppression list:** gate submissions checked against the standard suppression/DNC lists before any follow-up sends.
- **Follow-up:** short post-download sequence (welcome → tips → family intro). Sequence content is its own task, not part of the plugin build.
- **Launch:** KVR listing + news post (KVR = #1 attribution channel), BPB pitch (free plugins are their core beat), Reddit per posting rules. All outbound sends/posts are Tier 2 (queued for approval).

## 7. Testing & verification

- **DSP unit tests:** noise-floor tracker convergence on synthetic noise; expander gain-curve correctness; Δ null test (Δ + processed must sum to input within ε); bypass null; denormal stress.
- **pluginval** (strictness ≥8) + **auval** clean on every build.
- **Listening battery:** curated test set — vocal + hiss, vocal + room tone, vocal + hum, vocal + fan/AC — verified at SUPPRESS 25/55/90 for artifact-free behavior (no warble; failure mode must be gentle dulling only).
- **GUI:** parameter round-trip (host automation ↔ WebView), state save/restore, resize, both DAW smoke tests (Logic, Reaper) before ship.

## 8. Success criteria

- v1 ships Mac+Win, VST3/AU/AAX, free, email-gated at `/still`.
- Email capture live and feeding the list (the actual business goal).
- Zero-latency operation confirmed; no musical-noise artifacts in the listening battery.
- Launch posts live on KVR + BPB pitch sent (post-approval).

## 9. Out of scope (v1)

- ML denoising, FFT deep-clean mode, de-reverb, multichannel/surround, Linux builds (revisit v1.1 — research says Linux earns outsized goodwill), presets, localization, paid "Pro" tier.
