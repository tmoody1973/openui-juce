# Vendored: OpenUI standard component library spec

- Package: `@openuidev/react-ui` 0.20.3 (npm), licence MIT (Thesys Inc.)
- What: `library.json` is `openuiLibrary.toSpec()` from `@openuidev/react-ui/genui-lib`: 82 components, root `Stack`.
- Exported: 2026-12-12 with `tools/export-library/export.mjs`, run as plain `node` (no tsx, no CSS stub needed:
  the package ships built ESM, so importing `genui-lib` pulls in no CSS or browser globals).
- Command: `cd tools/export-library && npm ci && node export.mjs <scratch-dir>`; copy `<scratch-dir>/library.json` here.
  Peer ranges resolved to react 19, zod 4, zustand 4.5.5 (exact versions in `tools/export-library/package-lock.json`).
- The export is deterministic: two runs give identical bytes.
- Embedded into the module by `tools/embed/embed.py` (see `modules/openui_juce/components/embedded/`).
- Do not edit. `../SHA256SUMS` is checked by the `vendor_integrity` test.
