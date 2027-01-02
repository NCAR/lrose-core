# LROSE servers

This directory holds the planning documents for upgrading the LROSE data-server
layer: DsServer, DsMessage, the Ds* client classes and the apps in
`apps/dsserver`.

| Document | Contents |
|---|---|
| [ServerUpgradePlan.md](ServerUpgradePlan.md) | Draft upgrade plan: goals, use cases, target architecture, wire design, phased roadmap, open questions |
| [ServerLayerReview.md](ServerLayerReview.md) | Findings from a code review of the current layer: architecture, protocols, security issues, bugs, Radx, display clients |

Status: draft for iteration, on branch `server-devel`. All the open
questions in section 9 of the plan (Q1–Q21) are now decided, except Q5
(XML or JSON; TaXml favoured) and Q16 (containers), which are deferred.

## Phase 0 progress – harden the legacy layer

Phase 0 changes the legacy code only, with no protocol change. See section 7
of the plan for the details of each item and section 2 of the review for the
S-numbered findings.

| Item | Status |
|---|---|
| Servers refuse to run with privilege (dsserver base classes: `DsProcessServer`, `DsThreadedServer`, `ProcessServer`) | **Done** – `f5cb53374` on `server-devel`, `5c309ea67` on master |
| Same check in the standalone socket servers (`ChillSdbServer`, `GtsSockIngest`, `RdasSim`, `SpolS2DAngles`, `TsPrint`/`IpsTsPrint` server modes, `procmap`) | To do |
| S1: DsServerMgr runs only data servers from the DsLocator table; no `system("snuff ...")` | **Done** – `4ad44f7bb` on `server-devel` |
| S2, S3: cap message lengths in `Socket`, bound `stripHttpHeader`, always check DsMessage parts | To do |
| S4: bounds checks in DsSpdb and DsFmq client parsing | To do |
| S5: harden RadxMsg | To do |
| S6: DsLdataServer honours secure and read-only modes | To do |
| S10: procmap and DataMapper accept registrations only from local processes; status queries stay open to all hosts | **Done** – `44a15456f` on `server-devel` |
| Cleanup: `PROCMAP_HOST`/`PROCMAP_HOST2` removed; PMU always registers with the local procmap | **Done** – `8949a4909` on `server-devel` |
| S11: no predictable `/tmp` names in `Mdvx_ncf.cc` (`mkstemp()` in a private directory) | To do |
| Bugs: DsFmq NULL socket; DsClient write retry; `*Threaded` overrides; empty `DATA_DIR` | To do |
| Lucid: narrow the NetCDF lock scope; remove stale tunnel and proxy defaults | To do |
| Fuzz harness for the message parsers | To do |
| Jazz: import the latest code from RAL CVS into `lrose-jazz`; re-check review section 5.3 (separate repository) | To do |
