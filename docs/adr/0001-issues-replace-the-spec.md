# Issues replace the spec as the plan for future work

`docs/SPEC.md` was the right tool for building v1, but that work is finished. Keeping it, `PROGRESS.md` and
`docs/plans/` in step with the code was manual work, and they had already drifted: agents told to read the spec
first were misled by stale statements. So GitHub issues now say what comes next, code and tests say what the
project does today, and the spec was deleted once everything lasting in it had a new home.

## Consequences

- Git history is the archive. The spec wasn't kept in a shortened or archived form.
- "Spec" now means an issue, never a file in the repo.
- The API contract (`docs/protocol.md`) and the hardware findings (`docs/rnet-notes.md`) stay as documents.
