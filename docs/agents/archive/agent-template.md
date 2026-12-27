# Adopt the shared agent template

## Outcome and baseline

The project should verify a pinned agent release offline while keeping its native C++, Qt and Python rules. Start from `222b8ab` on `chore/adopt-agent-template` in a separate checkout. The user's existing edits and application files are outside this task.

## Ownership and acceptance

The template builder owns synchronization and verification tests upstream. The primary agent integrates the reviewed release, renames the two tester profiles and preserves graph and native workspace cases in [project instructions](../project.md). Compare the profile, rules outside the shared markers, credentials policy and plugin manifest to the baseline. Verify the setup, generated files, C++ header check and clean regeneration. A separate read-only reviewer checks the final candidate.

## Verification

The [lock](../template.lock.toml) pins version 1.0.0. A fresh comparison against the private release reported no differences. A second application wrote nothing. The profile, plugin manifest, client permissions and text outside the shared markers matched the baseline. The tester examples remained in the project guide.

On Windows with Python 3.13, the [setup checks](../workflow.md#maintain-this-setup), offline release verification, all 98 tooling tests and the C++ header check passed. The template's regression cases cover release pins, protected edits, rejected multi-project updates and rollback. No application behavior changed.
