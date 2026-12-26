# One repo and one version number for firmware and integration

The firmware and the integration share a network API and must be updated together, so they live in one repo and
carry one version number. One release holds a matched pair, and an API change reaches both halves, the fake bridge
and `docs/protocol.md` in the same change. HACS ignores everything outside `custom_components/`, so a shared repo
doesn't get in its way.

## Consequences

- A change to only one half still raises the version of both. The release workflow refuses a release unless the
  tag, `manifest.json` and the firmware version match.
- The API has its own version, `proto`, which only a breaking API change raises. If the two halves disagree on it,
  Home Assistant shows a repair notice.
