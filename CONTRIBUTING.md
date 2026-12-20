# Contributing

Changes reach `main` through pull requests. Each pull request should do one thing and say why it belongs in the DAW.

## 1. Create a feature branch

Start from an up-to-date `main` and name the branch after the change:

```bash
git checkout main
git pull origin main
git checkout -b feat/short-description
```

Use `fix/` for a bug fix, `docs/` for documentation only, and `refactor/` for a change that keeps behavior the same.

## 2. Make the change

- Keep the audio callback free of allocation, locks, logging, and file I/O. `Engine::process` runs on the audio thread, and the realtime guard tests count any allocation there.
- Do not add JUCE sources or the ASIO SDK. CI runs `tools/check_no_juce.py` and `tools/check_no_asio_sdk.py` and fails if either appears.
- Add or update a Catch2 test in `tests/` for behavior you change.
- If you change the project file, update [docs/PROJECT_FORMAT.md](docs/PROJECT_FORMAT.md).
- If you add a feature, add a dated line to [CHANGELOG.md](CHANGELOG.md).

## 3. Commit

Use conventional commit messages: `feat`, `fix`, `chore`, `docs`, `refactor`, or `test`, followed by a short summary. Reference an issue with `#<number>` when there is one.

```bash
git add -A
git commit -m "feat(mixer): add a pan law option to the master strip"
```

## 4. Push and open a pull request

```bash
git push -u origin feat/short-description
gh pr create --base main --fill
```

In the pull request description, explain:

- **Why** this change should be in the repository: the problem it solves or what it lets a user do.
- **What** changed, in a few sentences.
- **How you checked it**: the tests you added, and screenshots from `--screenshot` for UI changes.

CI builds and tests Windows, Linux, and macOS, plus Linux AddressSanitizer and ThreadSanitizer jobs. A pull request is ready to merge when all of them pass.

## 5. Releases

Maintainers release from `main` by pushing a `vX.Y.Z` tag. That publishes a signed, notarized macOS DMG with the newest `CHANGELOG.md` section as its notes. See [BUILDING.md](BUILDING.md#releases).
