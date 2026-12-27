---
description: Pre-flight check for agent work (proxy, shim, ollama, indexes, model pins, env)
---
Run the doctor:

    .opencode/scripts/doctor.sh

If everything is [ok], answer in one line: "doctor: all green".
Otherwise list each [!!] line and its remedy (index rebuild, service
restart via systemd user unit, pin update). Do not start heavy work —
builds, tests, dispatches — while any check is red.
