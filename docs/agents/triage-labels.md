# Triage Labels

The skills speak in terms of five canonical triage roles. This file maps those roles to the actual label strings used in this repo's issue tracker.

| Label in mattpocock/skills | Label in our tracker | Meaning                                  |
| -------------------------- | -------------------- | ---------------------------------------- |
| `needs-triage`             | `needs-triage`       | Maintainer needs to evaluate this issue  |
| `needs-info`               | `needs-info`         | Waiting on reporter for more information |
| `ready-for-agent`          | `ready-for-agent`    | Fully specified, ready for an AFK agent  |
| `ready-for-human`          | `ready-for-human`    | Requires human implementation            |
| `wontfix`                  | `wontfix`            | Will not be actioned                     |

When a skill mentions a role (e.g. "apply the AFK-ready triage label"), use the corresponding label string from this table.

## Labels of our own

These say whether we mean to do the work. They sit beside the triage labels and don't replace them.

| Label     | Meaning                                                                    |
| --------- | -------------------------------------------------------------------------- |
| `planned` | We intend to do this, though it may still need decisions                   |
| `idea`    | A parked idea with no commitment                                           |

**Triage skips issues labelled `idea`**: leave them out of triage lists and give them no triage label. Promoting one is the maintainer's decision: replace `idea` with `planned`, then triage it as usual.
