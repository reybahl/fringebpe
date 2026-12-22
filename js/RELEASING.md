# Preparing the npm package

The package manifest in this source tree stays private. Only the staged archive is intended for npm. The release contains five Node-API binaries, one browser-compatible WASM binary, two vocabulary images, TypeScript declarations, the JS loaders and the C sources and notices. It has no install-time hooks.

1. Set the version in `js/package.json` and the CDN example in `js/README.md`. Push the release changes to the private repo.
2. Run the [npm prebuilds workflow](../.github/workflows/npm-prebuilds.yml) on that revision. Check that the source for the binaries, JS loader, types and models matches your checkout. The workflow builds the WASM module once and checks both backends against 5,558 tiktoken examples per model on each platform.
3. Download the artifacts and assemble the tarball from the repository root. The example uses an empty directory for one run.

```sh
run_id=51129158493
artifacts=".scratch/js/npm-$run_id"
gh run view "$run_id" --json headSha,conclusion
gh run download "$run_id" --dir "$artifacts"
bash js/pack.sh "$artifacts"
```

4. Test the exact archive. Set CHROME to the installed Chrome executable to include the browser check. That check requires `npm ci --ignore-scripts --prefix js/browser`. Run from a machine with one of the supported native targets and the matching development headers if rebuilding from source.

```sh
archive=js/fringebpe-0.1.0.tgz
bash js/check-package.sh "$archive" "$artifacts/wasm-and-fixtures"
npm publish --dry-run --ignore-scripts --access public "$archive"
```

5. For an authorized release only, publish the tested archive from a signed-in npm account. Compare the registry's dist.integrity against the tarball and check clean registry installs with npm and Bun. The repository may remain private.
