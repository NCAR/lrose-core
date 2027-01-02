# SPDB upgrade

This directory holds the review and upgrade plan for SPDB, the Symbolic
Product Data Base: `libs/Spdb`, `libs/rapformats`, `apps/spdb_utils` and the
SPDB servers.

| Document | Contents |
|---|---|
| [SpdbUpgradePlan.md](SpdbUpgradePlan.md) | Draft plan: NetCDF/CF day files, payload tiers, journal, compaction and crash recovery, 64-bit, phases, decisions |
| [SpdbReview.md](SpdbReview.md) | Review of the storage layer, with findings and summaries of the other reviews |
| [SpdbServerReview.md](SpdbServerReview.md) | Wire protocol, `DsSpdb`, `DsSpdbServer`, Symprod translators, security |
| [SpdbDataTypes.md](SpdbDataTypes.md) | Every product ID: payload layout, users, proposed NetCDF/CF mapping |
| [SpdbUsage.md](SpdbUsage.md) | Which apps and clients use SPDB, and how |

Status: draft for iteration, on branch `spdb-devel`.
