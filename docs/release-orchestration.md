# Event-driven release orchestration

The Windows CI workflow no longer queries other workflow runs or waits in
sleep/retry loops. A main-branch push explicitly marked `[publish-v0.6.1]`
starts a same-run reusable screenshot capture job alongside the Windows test
job. The release job depends on both successful jobs and downloads their
same-run artifacts; GitHub Actions handles scheduling.

The release capture must produce exactly 27 PNGs, one per numbered scenario.
The CMake version must match the requested release. The existing four
explicitly permitted global atom access-denied skips remain the only
release-test exemptions. A failed test or incomplete screenshot capture
prevents publication. The old v0.5 release marker is retired for this
development version. Ordinary screenshot workflow runs still publish their
main-branch captures as before, and the release-only capture does not publish
a separate screenshot commit. No release is requested by this change.

The reusable capture-only workflow uses read permissions and a clean output
folder. The standalone Screenshots workflow owns repository publication.
Manual Windows CI runs with `verify-release: true` exercise the dependency
and artifact verification path without creating a release.
