# export-library

Produces the two vendored inputs of the renderer from npm packages pinned in `package.json`
(the lockfile is committed; `node_modules/` never is).

```
cd tools/export-library
npm ci
node export.mjs "$TMPDIR/oui-export"                  # library.json + icons/*.svg
cp "$TMPDIR/oui-export/library.json" ../../vendor/openui-react-ui-0.20.3/library.json
python3 make_icons_zip.py "$TMPDIR/oui-export/icons" ../../vendor/lucide-0.562.0/icons.zip
cd ../.. && python3 tools/embed/embed.py text  vendor/openui-react-ui-0.20.3/library.json modules/openui_juce/components/embedded/StandardLibraryData.cpp standardLibraryJson
python3 tools/embed/embed.py bytes vendor/lucide-0.562.0/icons.zip modules/openui_juce/components/embedded/LucideData.cpp lucideZip
(cd vendor && shasum -a 256 -c SHA256SUMS)             # after regenerating SHA256SUMS
```

`export.mjs` prints the component count; the renderer expects 82.
