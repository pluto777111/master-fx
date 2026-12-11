# Master FX and Track OTT (switch)

A settings extension with no code of its own: adding this folder to a build collection turns on the insert that `patches/ott-insert.patch` adds to the SDK. Without the patch, the SDK rejects its `ott_insert` capability. See the repository's README for the controls.

## Tests

With the patches applied, from the SDK's root:

```bash
clang++ -std=c++20 -O1 -Isdk/include -Isdk/platform/opxy-1.2.1 /path/to/master-fx/tests/insert.cpp -o insert && ./insert
```

It checks the controls, saving, Match and output cap, and ends with `ALL OK`. `tests/screen.cpp` builds the same way; it checks that Master FX's moving screen never draws anything the OP–XY would refuse or that leaves the screen.
