# Still v1.0.0 — Release Checklist (human-gated steps)

Built + validated by agent: VST3/AU/AAX Release artefacts, pluginval 8 + auval clean,
listening battery approved, unsigned PKG in dist/.

Remaining steps require Stan (signing is human-gated per autonomy policy):

0. [ ] Stan's formal listening verdict on test-audio/ battery (proceeded on "keep going" 2026-07-08; re-confirm before public launch).
1. [ ] AAX PACE wrap (Shipping Playbook order — per Alex Gallo 2026-05-21):
       codesign --force --deep the UNWRAPPED Still.aaxplugin FIRST,
       then PACE/musedrm wrap, then re-sign, then notarize.
2. [ ] codesign VST3 + AU + Standalone with Developer ID Application.
3. [ ] Rebuild PKG from signed artefacts (installer/build-installer.sh), productsign
       with Developer ID Installer, notarize + staple.
4. [ ] Windows build via CI (same repo pattern as De-Sipper/Carbonator) — separate task.
5. [ ] Create GitHub repo mixedbysoda-stack/still + push (Tier 2 approval).
6. [ ] Site funnel: /still landing page, email gate, $0 PRODUCTS entry, delivery email
       (separate plan — spec §6).
7. [ ] Launch: KVR listing + news, BPB pitch (all outbound = Tier 2 approval).

Naming rules (from clearance 2026-07-07): always "Still by Carbonated Audio" in
titles/listings; NEVER file trademark registration without counsel.
