#!/usr/bin/env bash
# Vendor the OpenUI Lang spec and conformance fixtures at a pinned commit.
# Usage: tools/vendor-spec.sh <commit>
# Result: spec/ holds a verbatim copy of upstream spec/, VENDORED.md and SHA256SUMS,
# and is made read-only. Re-running replaces it.
set -euo pipefail

commit="${1:?usage: tools/vendor-spec.sh <commit>}"
repo_url="https://github.com/thesysdev/openui.git"
root="$(cd "$(dirname "$0")/.." && pwd)"
dest="$root/spec"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

git -C "$tmp" init -q upstream
git -C "$tmp/upstream" remote add origin "$repo_url"
git -C "$tmp/upstream" fetch -q --depth 1 --filter=blob:none origin "$commit"
git -C "$tmp/upstream" sparse-checkout set spec LICENSE
git -C "$tmp/upstream" checkout -q FETCH_HEAD

licence="$(head -n 1 "$tmp/upstream/LICENSE" | sed 's/^ *//; s/ *$//')"
date_utc="$(git -C "$tmp/upstream" log -1 --format=%cI)"

if [ -d "$dest" ]; then chmod -R u+w "$dest"; rm -rf "$dest"; fi
cp -R "$tmp/upstream/spec" "$dest"
cp "$tmp/upstream/LICENSE" "$dest/LICENSE.upstream"

cat > "$dest/VENDORED.md" <<EOF
# Vendored: OpenUI Lang specification and conformance fixtures

- Source: $repo_url, folder \`spec/\`
- Commit: \`$commit\` (committed $date_utc)
- Upstream licence: $licence (full text in \`LICENSE.upstream\`)
- Vendored by \`tools/vendor-spec.sh\`. Do not edit these files; re-run the script.
  \`SHA256SUMS\` is checked by the \`spec_integrity\` test.
EOF

(cd "$dest" && find . -type f ! -name SHA256SUMS | LC_ALL=C sort | xargs shasum -a 256 > SHA256SUMS)
chmod -R a-w "$dest"
echo "vendored $commit into $dest"
