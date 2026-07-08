# Still v1.0.0 — Release Checklist (human-gated steps)

Built + validated by agent: VST3/AU/AAX Release artefacts, pluginval 8 + auval clean,
listening battery rendered (verdict = item 0), unsigned PKG in dist/.

Remaining steps require Stan (signing is human-gated per autonomy policy):

0. [ ] Stan's formal listening verdict on test-audio/ battery (proceeded on "keep going" 2026-07-08; re-confirm before public launch).
0.5 [ ] DAW smoke tests (Logic + Reaper): load VST3+AU, verify suppression on a noisy vocal,
        **transport stop/start → suppression must resume immediately** (regression for the
        silence-collapse fix), dial/output/delta automation, quit/relaunch state round-trip,
        dial drag feel + double-click resets + delta waveform flip (Task-7 deferred GUI checks),
        CPU glance vs De-Sipper (spec §4 target, one instance each).
1. [ ] AAX PACE wrap (Shipping Playbook order — per Alex Gallo 2026-05-21):
       codesign --force --deep the UNWRAPPED Still.aaxplugin FIRST,
       then PACE/musedrm wrap, then re-sign, then notarize.
       BLOCKER: Still has NO PACE wrap config yet — create a Sign-Only wrap
       config on PACE Central (like On Tap/Tonic) and note its GUID.
2. [ ] codesign VST3 + AU + Standalone with Developer ID Application.
3. [ ] Rebuild PKG from signed artefacts (installer/build-installer.sh), productsign
       with Developer ID Installer, notarize + staple.

   Items 1-3 are ONE command now (pre-wired by agent 2026-07-08; certs verified in
   Keychain: Dev ID Application 45C26CF1..., Dev ID Installer 0BA1FB2A...):

       STILL_WCGUID=<PACE GUID> PACE_ACCOUNT=<iLok id> ./scripts/sign-and-notarize.sh

   One-time first (NO notary profile exists in keychain as of 2026-07-08 — verified):
       xcrun notarytool store-credentials AC_NOTARY \
         --apple-id <appleid> --team-id K7FRP77ZZK --password <app-specific-pw>
   Note 2026-07-08: the AAX copied to /Library/.../Avid/Audio/Plug-Ins at 17:20 was
   NOT signed (adhoc, Gatekeeper-rejected) — whatever ran did not sign the binary.
4. [ ] Windows build via CI (same repo pattern as De-Sipper/Carbonator) — separate task.
5. [ ] Create GitHub repo mixedbysoda-stack/still + push (Tier 2 approval).
6. [ ] Site funnel: /still landing page, email gate, $0 PRODUCTS entry, delivery email
       (separate plan — spec §6).
7. [ ] Launch: KVR listing + news, BPB pitch (all outbound = Tier 2 approval).

Naming rules (from clearance 2026-07-07): always "Still by Carbonated Audio" in
titles/listings; NEVER file trademark registration without counsel.
