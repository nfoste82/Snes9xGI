# Agent context management

Owner preference: check long-running agents at substantial boundaries. **Above
220,000 current-context tokens, compact before beginning received new work**.
Receive and save the assignment first; it is not necessary to compact before
receiving it. New work includes a new implementation, review, audit or follow-up
phase. Do not compact an idle/completed session just because it may receive more
work, or solely at task completion in anticipation of reuse. During ongoing work,
**at 250,000 tokens or more, request compaction at the next safe boundary**.
This is an
orchestrator workflow, not an installed background monitor or a guarantee of
automatic threshold notifications. Models do not inherently know exact context
size. Apply this policy when delegation is otherwise authorized; it does not
authorize spawning additional agents just to monitor usage.

Both rules apply to each agent's own session and the parent/orchestrator. A parent
may deliver the assignment before the child compacts; the child must preserve it
and compact before executing the new work when above 220,000 tokens. Do not
compact an unassigned child preemptively. Use the latest-request estimate, not lifetime
usage. Save the active task, agent IDs/ownership, pending background jobs and gate
status to a durable handoff first; then request compaction for the parent session
through the supported API. Do not claim completion merely because the compaction
request was admitted. All three project agent definitions require self-checks
and automatic compaction requests; the parent also checks delegated sessions.

## Checkpoints

Remember the last estimate and check according to work volume, not elapsed time:

| Last estimate | Next useful checkpoint |
| --- | --- |
| Below 200k | After a substantial task completes |
| 200k–220k | After a major file-read, test-output or review batch |
| Above 220k, below 250k | After receiving new work, save it and compact before beginning it; otherwise check at the next substantial boundary |
| At least 250k during ongoing work | Request compaction at the next safe step boundary |

Large tool outputs can justify an earlier check. Do not query on every agent
interaction, repeatedly poll a running session, or inject reminder messages
solely to measure growth. Prefer fresh sessions for independent work; compact
before continuing a large session whose continuity is valuable. Routine checks
need no user-facing narration; report compactions, failures or material limits.

## Lightweight OpenCode V2 API

Load the OpenCode skill when using or troubleshooting these APIs. Use the normal
authenticated `opencode api` command; do not inspect the database or invent a
server address. The following routes were verified against the running OpenAPI
contract on October 28, 2026:

```sh
opencode api get '/api/session/SESSION_ID/message?limit=1&order=desc&type=assistant'
opencode api post /api/session/SESSION_ID/compact --data '{}'
```

The CLI response envelope is `{ "data": [...], "cursor": ... }`. Read
`data[0].tokens` from the newest assistant message, not a top-level `tokens`
or `items` field. A useful estimate at that
model-step boundary is:

```text
input + cache.read + cache.write + output
```

This includes cached prompt tokens, not merely uncached `input`. It estimates
the latest model context plus generated output; it is not an exact live count
after subsequent tool results or queued inputs. Provider accounting can vary.
Self-check using the harness-provided `OPENCODE_SESSION_ID`; parents use the
exact child session ID returned by delegation. Never guess a session ID.
Do not sum historical requests or use cumulative session token totals. Do not
add reasoning again without confirming whether the provider already includes it
in output. If usage is absent or ambiguous, say so rather than inventing a count.

Filter the response locally and return only session ID, estimate and decision.
Do not retrieve `/context`, export whole sessions, print schemas, or repeat API
discovery for routine checks. If the installed contract differs, inspect its
OpenAPI selectively before proceeding.

## Compaction safety

- Compact only the intended session: **above 220,000 before beginning received
  new work**, or **at least 250,000 during ongoing work**. An idle/completed
  session need not compact until it actually has more work to begin.
  Do not interrupt tests, kill processes, or discard working files.
- The verified compaction endpoint admits an inbox request and steers at the
  next step boundary. Admission is not proof that compaction finished. Do not
  poll for completion; use normal completion events or inspect once at the next
  meaningful handoff if needed.
- Before a complex handoff, ensure durable reports retain source/input pins,
  authorized scope, owned files, completed and pending jobs, exact commands,
  failures, acceptance gates and next actions. Compaction must preserve these.
- The orchestrator should request compaction directly when available. A child
  may use the same supported API for itself when permitted and its session ID
  is known; asking it to "remember less" is not actual compaction.
- If compaction is unavailable or fails, retain the handoff and start a fresh
  session when safe. Never claim a context was compacted solely because the
  agent produced a summary or a request was queued.
