# Shieldbreak: Hermes and WSL handoff

## What is on GitHub

- Current project baseline: `73a39b044a04f2c6bbe24acbae6895257d43a345` on main at the time of this handoff.
- The archived Hermes candidate at `b951fbe32615f186dabb29a1b6701e8e0a8d2c37` is preserved on `night/keel-engine` and `wt/t_78c631f8`.
- The Hermes PR #25 review used `1999619ac9ab63ccd661283a2cf447eab5eb7c76` and GitHub's test merge `e2c4ce1fb531b0dbd6a2d01f7b6b05b9d7e5318d`. These were review inputs, not new unpublished changes.
- No private chat history, credentials, local settings, temporary builds, or third-party engine source are part of this handoff.

## How to route new work

Start in Hermes for intake and coordination. Give it one outcome, an exact starting commit, scope, and a pass/fail check. Approve the handoff before launch.

- **Windows coding:** T3 Code → OpenCode → an explicitly selected model.
- **WSL coding or review:** Orca → Pi → an explicitly selected model. Requires the Ubuntu host to show Connected in Orca.
- The two routes answered test prompts through their own isolated practice repositories. They are not wired to auto-dispatch to the game. Start each gameplay change on its own branch or worktree. Do not silently switch providers, merge automatically, or resume the old queue.
- For a fair comparison, try the same small task, starting revision, model and effort in both routes. Compare the diff, actual test results, and how much intervention each required.

## Unfinished QA

- **Body drift:** Reproduce the reported slide on the playable build. Verify the visible body settles after its normal fall; compare matched before/after runs rather than relying on the actor root alone.
- **Hand alignment:** Check both hands at idle and in motion on the affected in-game models. Preserve the working reference and capture equivalent views for comparison.
- A bot smoke test on `fed2dadc2eaa5cf3034d6ae93f832d818a8b2a28` passed five checks. It did not verify either visual defect or FPS. Before accepting a fix, build and test the exact candidate revision and save the evidence.
