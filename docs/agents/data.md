# Data, integrations and recovery

Trace the contract through writers, readers and external callers. Define compatibility, migration, rollback and error behavior before changing a format. Exercise normal, boundary and rejected input through the same public interface.

Use disposable data. Verify that rejection leaves valid state intact. For a migration, test an old record, an interrupted write, recovery and a second run. Compare identifiers and record counts before and after.

For external calls, use controlled responses. Check unavailable dependencies, duplicate submissions and retries. Where operations overlap, exercise cancellation and late results. Confirm resources are released and stale results cannot overwrite current state.
