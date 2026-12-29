---
name: implement-bead
description: Delivers one ready Beads issue in a sibling Git worktree. Use when the user asks to implement a specific Bead using the repository's test-first, Conventional Commit, and verified delivery workflow.
---

# Implement one Bead

Follow `AGENTS.md` and load the `beads` and `incremental-implementation` skills. Work on exactly the requested project issue ID. If the request is missing an ID, contains more than one, or asks only for advice, do not claim work. Treat IDs as data, never as shell input.

## 1. Preflight and claim

- Run `bd prime`, `bd show`, and `bd ready`. Read the acceptance criteria and dependencies. Stop if the bead is closed, blocked, or already claimed; don't take it over automatically.
- Record the invoking checkout, branch, and HEAD. Require a clean working tree and a non-default delivery branch tracking the same-named branch on `origin`, up to date after fetching. If the checkout, default branch, or upstream can't be established, stop and report what is missing.
- Only after both checks pass, claim the bead with `bd update <id> --claim`.

## 2. Isolate and verify

- Use `bd worktree create` to make a sibling worktree. Use a path based on the bead ID and a scoped branch such as `fix/<slug>`, `feat/<slug>`, or `docs/<slug>`. Don't overwrite an existing branch or worktree. Verify that the new worktree is on the intended branch at the recorded HEAD before editing. Use explicit checkout paths or `git -C` for subsequent commands.
- Implement only the bead's acceptance criteria. For a behavior change, demonstrate a focused test failing before the fix and passing afterward. For design or validation work, produce the proposal or evidence without changing production behavior.
- Run the applicable repository tests, build, and lint or quality checks. For changed Agent Skills, run `skills-ref validate <skill-directory>` for each affected skill, as described in the [Agent Skills validation spec](https://agentskills.io/specification#validation). Review the diff and stage only the bead's files. Report failed or unavailable required checks rather than treating them as passes.

## 3. Deliver only when authorized

- Commit, merge, and push only when the user has authorized those actions. Pi's documented `/implement <bead-id>` command requests all three for this delivery. Loading this skill by itself grants no such authority. Explicit limits and required approvals always win.
- When authorized, create an atomic Conventional Commit with a bead reference. If maintainer approval is still required, preserve the proposal or evidence in the worktree and stop before merging or closing the bead.
- Before merging, verify the invoking checkout is still clean and on the recorded branch and HEAD, and that the upstream has not advanced. Merge with `--no-ff` and confirm the resulting tree matches the tested topic tree.
- Push the topic branch and invoking branch with one non-force atomic push to `origin`, using their explicit branch refs. Verify both remote refs. Never push the default or a protected branch under this workflow, bypass branch protection, or force-push. On merge or push failure, stop and report the exact command, error, and local state.

## 4. Handoff

Close the bead only after its acceptance criteria, required reviews, and delivery succeed. Otherwise append a progress note with evidence and the unresolved gate. Report the worktree, validation, commits, remote status, and bead status. Leave the worktree in place. Beads sync is a separate action.
