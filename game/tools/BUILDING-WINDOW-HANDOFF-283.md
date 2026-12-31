# 0.3.283 Map Handoff Preview
This exact-base source candidate builds on 0.3.281. It has NOT been applied to production.

- A normal geographic rebase compares building footprints in the same 220m neighbourhood, using the map's declared coordinate frame. A sharply depleted candidate cannot clear an already populated resident scene while enough supported road/terrain remains to retry.
- The minimum retained distance rises with driving speed. Near the edge, during explicit warps, and for unlike coordinate frames the guard does not block progress. It does not keep old physical collision or claim general seamless cross-window replacement.
- No regional exceptions, save migrations, generated fallback height, or changes to the shared Unreal installation are made by this source delta.
- The earlier 0.3.281 generic foliage and local-material copy protections remain. This read-only inspection and isolated apply does not establish Windows Unreal visual compatibility.
- Run tools/test-building-window-handoff.cpp with an ordinary C++20 compiler to verify the 12 portable assertions. Actual Unreal build/Cook, high-speed and foliage observation, and production release are gated on a clean verified SDK.

