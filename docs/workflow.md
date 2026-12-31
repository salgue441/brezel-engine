# Git workflow

## Branches

- `main`: stable. Only receives merges from `develop` when a milestone (or a meaningful slice of one) is complete and CI is green. Tagged at milestone ends (`m0`, `m1`, ...).
- `develop`: integration branch. Every feature branch lands here.
- Feature branches, cut from `develop` and merged back into it:
  - `feature/<name>` new capability (`feature/core`, `feature/vulkan-rhi`)
  - `fix/<name>` bug fix
  - `docs/<name>` documentation only
  - `chore/<name>` tooling, CI, repository housekeeping
  - `refactor/<name>`, `test/<name>` as needed

Rules:
- Merge into `develop` with `git merge --no-ff`, so each feature stays visible as a unit in history.
- The tip of every feature branch must build and pass tests before merging.
- Keep branches short-lived and one concern each; rebase on `develop` before merging if it moved.

## Commits

- **One commit per logical change.** Do not bundle unrelated work, and do not split one change across commits that cannot stand alone.
- Subject: imperative mood, 72 characters or fewer, prefixed with a type and optional scope:
  `feat(core): add arena allocator`, `fix(platform): clamp frame step`, `docs: add UI design`, `build: pin SDL3`, `test(core): cover handle equality`, `ci: add Linux jobs`, `chore: add clang-format`, `refactor(...)`.
- Body (optional): why the change exists, not a description of the diff.
- **No AI attribution** in commit messages or pull request descriptions: no `Co-Authored-By` lines for tools, no "generated with" footers.

## Enforcement

A `commit-msg` hook in `.githooks/` rejects AI attribution and over-long subjects. Enable it once per clone:

```
git config core.hooksPath .githooks
```

## Releases

When a milestone closes: merge `develop` into `main` with `--no-ff`, tag it (`git tag -a m0 -m "M0: foundation"`), and push both.
