# Releasing FringeBPE

A new stable version tag on a commit reachable from `main` triggers [publish.yml](.github/workflows/publish.yml). Ordinary pushes run tests. Manually dispatching the publish workflow **only rehearses** a release, even when you select a tag. The workflow never creates a Git tag itself.

## Rehearse without publishing

```sh
gh workflow run publish.yml --ref main
gh run list --workflow publish.yml
```

The [first rehearsal](https://github.com/reybahl/fringebpe/actions/runs/51185293358) used 0.1.0. A clean run should show green checks for version, quality, wheels, prebuilds and verify. The last three jobs should be skipped. The npm publish simulation runs offline. The workflow stores the tested files and their SHA-256 checksums in the private `verified-release` workflow artifact for seven days. This checks packaging and installation without asking a registry to accept a new upload.

## Publish a new version

1. Update the version in [js/package.json](js/package.json) and [release/pypi/pyproject.toml](release/pypi/pyproject.toml) to the same stable number. The root pyproject is for development only. The npm packaging step pins the CDN example to the new version.
2. Commit the changes and get them onto main. Verify the chosen release commit, then optionally run the rehearsal above. Run `python3 release/versions.py` with Python 3.11+ to see the version. The tagged path also checks both registries for existing releases and downgrades.
3. **Only when ready to publish publicly**, create and push the new tag. The example assumes both manifests on main have already been updated to 0.1.1.

```sh
git switch main
git pull --ff-only
git tag v0.1.1
git push origin v0.1.1
```

The workflow accepts only new `vX.Y.Z` tags matching both manifests. The tag must point to a commit on main's history. Do not move tags. Let one release finish before pushing the next.

### What happens after the tag

- The [quality workflow](.github/workflows/quality.yml), [Python builds](.github/workflows/wheels.yml) and [native JS builds](.github/workflows/npm-prebuilds.yml) run against that revision. All must pass.
- A separate job verifies the distributions, installs a Linux wheel, packs npm and tests Node, Bun, TypeScript, the WASM fallback and Chrome. It stores the exact artifacts that the publish jobs will use.
- The npm and PyPI jobs run in that order, each with its own GitHub environment and short-lived OIDC credentials. Neither job checks out the repository or rebuilds the packages. Each verifies the checksums first.
- A final job checks npm integrity and every public PyPI file hash against the tested artifacts. Only after both match does it create a GitHub Release on the existing tag with generated notes, registry links, checksums and release assets. That release follows the repository's visibility. The packages and source distribution are public.

## Trust and recovery

Both registries use `reybahl/fringebpe` and workflow filename `publish.yml`. The GitHub environment names are `npm` and `pypi`. npm trusts the `npm` environment for publishing. Its GitHub deployment policy allows only tags matching `v*`. PyPI's original publisher accepts any environment and the workflow specifies `pypi`. Keep write access limited to trusted maintainers. The npm package's public repository URL will identify the GitHub repo on the next release. npm public provenance is disabled while the source repo is private.

Registry uploads are independent. If one succeeds, it cannot be rolled back by a failure in the next job.

- If a build fails, inspect the failure. Retry transient failures with **Re-run failed jobs**. If the tagged source needs a change, fix main and prepare a new version.
- If npm fails, check the registry before retrying. If it accepted the upload despite an error, compare its integrity against the saved tarball and investigate before taking further action. Avoid replacing a public version.
- If npm succeeded and PyPI failed, use **Re-run failed jobs** on the original run to reuse the same files and skip the successful npm job. PyPI skips already uploaded files and the final registry check verifies them.
- If only the final check failed, verify that the registries have finished processing and retry the failed job. Check for a partially created GitHub Release before retrying a failed attachment upload. Never create a second tag just to retry a successful upload.

[Actions runs](https://github.com/reybahl/fringebpe/actions/workflows/publish.yml) · [npm Trusted Publishing](https://docs.npmjs.com/trusted-publishers/) · [PyPI Trusted Publishing](https://docs.pypi.org/trusted-publishers/)
