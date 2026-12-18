# XMOS Library Agent Guidance

Before making changes, read the repository-specific guidance below and the
[XMOS agent instructions](https://github.com/xmos/xskills/blob/main/AGENTS.md).
Follow the central instructions to identify and consult relevant xskills guidance.

If central guidance is inaccessible, use this repository's README and relevant
documentation, preserve existing APIs and compatibility requirements, and report
the access limitation and any material verification gaps.

## Repository-Specific Guidance

<!--
Add only information an agent needs that this repository's README and
documentation do not already cover. Link to that documentation rather than
repeating it, and do not duplicate shared xskills instructions. Leave this
section empty if there is nothing to add.
-->

- Never commit WiFi credentials. The example reads them from
  `examples/app_wifi_xk_evk_xu316/src/wifi_credentials.h`, which is ignored by
  git; only `wifi_credentials.h.example` is tracked.
- Do not modify `third_party/`: the Silicon Labs driver and firmware are pinned
  submodules. Put xcore-specific code in the `sl_wfx_host_*` functions in
  `lib_wifi/src/wf200_host.c`.
