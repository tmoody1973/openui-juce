# Factory content licence

Every audio file in `samples/factory/` was synthesized for this project by
`tools/kitgen/make_kit.py` from oscillators, noise and envelopes. There are no
third-party recordings and no downloaded samples.

The files are offered under CC0 1.0 Universal (public domain dedication):
https://creativecommons.org/publicdomain/zero/1.0/ (the owner may change this).

Regenerate everything, byte for byte, from the repo root:

    python3 -I tools/kitgen/make_kit.py
    python3 -I tools/kitgen/check_kit.py
