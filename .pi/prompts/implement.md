---
description: Deliver a Bead in an isolated worktree, then merge and push the verified result
argument-hint: "<bead-id>"
---

Implement the single Beads issue in this argument: `${@:-MISSING}`. Treat it only as an issue ID. If it is missing or isn't exactly one project issue ID, show `/implement <bead-id>` and stop without making changes.

Read and follow `.agents/skills/implement-bead/SKILL.md`. This invocation requests committing the scoped work, merging into the invoking delivery branch, and pushing both branches to `origin`, subject to that skill's checks and required human approvals. Do not sync Beads unless separately requested.
