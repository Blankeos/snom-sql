# Releasing

1. Push everything to `main`, then run `just tag`. It asks for patch, minor or major, sets the version in `package.blood` and `main.blood`, adds the commits since the last tag to `CHANGELOG.md` (needs `git-cliff`), commits, tags and pushes. To write the notes by hand, commit a `## x.y.z` section first; it is kept.
2. The tag starts the Release workflow, which runs the unit tests, builds the app and publishes the GitHub release. It refuses a tag that differs from the version.
3. Then the Homebrew workflow writes `Casks/snom-sql.rb` in `blankeos/homebrew-tap` from `scripts/cask.sh`. It uses the secret `HOMEBREW_TAP_TOKEN`, which may write to that repository only.
4. If GitHub has no Mac runner free, run `just publish` from the tagged commit. The Homebrew workflow still runs by itself.
5. Run the Install check workflow (`gh workflow run install-check.yml`). It installs the cask on a clean Mac and removes it again.

GitHub runs the unit tests only. `just e2e` drives a real copy of the app, so run it here before a release.

The app is signed ad hoc. Don't strip quarantine or tell people to turn off Gatekeeper.
