# Vendored: Lucide icon set

- Package: `lucide-static` 0.562.0 (npm), licence ISC (full text in `LICENSE`). Matches the reference's `lucide-react ^0.562.0`.
- What: `icons.zip` holds every `icons/*.svg` of the package (1912 files), stored (uncompressed), by kebab-case file name.
- Built: 2026-12-12 with `tools/export-library/export.mjs` (copies the SVGs) then
  `python3 tools/export-library/make_icons_zip.py <scratch-dir>/icons vendor/lucide-0.562.0/icons.zip`.
  The zip is reproducible: sorted names, fixed timestamps, no compression.
- Embedded into the module by `tools/embed/embed.py` (see `modules/openui_juce/components/embedded/`).
- Do not edit. `../SHA256SUMS` is checked by the `vendor_integrity` test.
