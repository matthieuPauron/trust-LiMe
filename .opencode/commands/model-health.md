---
description: Check all OpenCode model pins (project, global, bot agents) against the live catalog
---
Run the model-pin health checker:

    python3 .opencode/scripts/model-health.py ~/Development/trust-LiMe

Report each stale pin with its file and the suggested replacement.
Do not edit config files unless I ask. If a pin uses a `-fast`/variant
suffix, note that it resolves through the base model.
