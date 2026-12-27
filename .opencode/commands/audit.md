---
description: Token burn of trust-LiMe sessions, per model and per session (pairs costs to task cards)
---
Run the usage audit for the last $ARGUMENTS days (default 7 if empty):

    python3 .opencode/scripts/usage-audit.py --days ${ARGUMENTS:-7}

Summarize: total fresh in/out per model, cache-read share, and the top
sessions with their titles. When the planner's task cards are known, pair
each card with its session(s) and give a one-line cost per card; flag any
card whose burn exceeds 5x the median as "card too coarse — split it".
