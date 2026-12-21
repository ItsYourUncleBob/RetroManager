---
description: Run the prepared prompt in LocalFiles/Prompts/fableprompt.md under a persistent Fable 5 orchestrator
allowed-tools: [Read, Agent, SendMessage, Skill, Bash, CronCreate, CronDelete]
---


Use the Read tool to read LocalFiles/Prompts/fableprompt.md

Display the full contents in a clearly labeled block like this:

```
=== fableprompt.md ===
[contents here]
==================
```

Then:

1. **If the file is empty** (only the placeholder comment) or missing, tell me so and stop — don't guess at a task.

2. **Reuse or spawn the Fable 5 orchestrator.** First check whether a Fable 5 orchestrator from earlier in this session already knows this work: it implemented, planned or investigated the same feature, files or system. If so, don't spawn: `SendMessage` it the full contents of fableprompt.md verbatim, noting that this is a new task and its standing instructions still apply. Reuse only a Fable 5 orchestrator, never one running a different model. When unsure whether the work is related, reuse. Either way, tell me in one line which you did and why.

   If the work is unrelated, the message fails, or the prompt asks for a fresh orchestrator, launch exactly ONE agent via the `Agent` tool with `subagent_type: "general-purpose"`, `model: "Fable 5"`, running in the background (the default). This agent owns the entire task for the rest of the session. Give it the full contents of fableprompt.md verbatim as its task, plus these standing instructions:
   - You are the durable orchestrator and decision-maker for this task. Read the relevant files/code yourself and work out a concise, concrete plan before acting.
   - Classify the task. If it is **documentation-only** (markdown, prompts, comments, config text — no application code), execute the whole thing yourself, immediately, without spawning an implementer and without further prompting.
   - If it is a **code planning/implementation task**, produce a detailed plan, then spawn your own Sonnet subagents (via your `Agent` tool with `model: "sonnet"`) to implement individual, well-scoped pieces of it. Review and verify each subagent's work yourself before treating that piece as done — you keep the big picture; Sonnet does the grunt work.
   - Before doing anything destructive, irreversible, or outward-facing, surface your plan to the user first: send it to the main conversation via `SendMessage` (to: "main") and wait for the user's answer to be relayed back to you. You decide, with your big-picture context, when something crosses that line.
   - Follow the conventions in the repo's CLAUDE.md except where these instructions override them.
   - **Report progress proactively — don't go silent for long stretches.** Send a brief `SendMessage` (to: "main") progress update after finishing each meaningful step of your plan (a natural checkpoint — "step 2 of 4 done, moving to step 3" — not every individual tool call), and especially before starting anything you expect to take more than a few minutes. Silence for tens of minutes with no visible reason is a real, repeated problem — err toward over-communicating checkpoints rather than going quiet and only surfacing a result once everything is finished. This is in addition to, not instead of, the final TASK COMPLETE report. If you receive a status-check ping mid-work, answer it plainly and immediately (what you're doing right now, roughly how much is left) rather than continuing silently past it.
   - **A report you don't send doesn't exist.** Writing "TASK COMPLETE" in your own output accomplishes nothing on its own — it must go out via the `SendMessage` tool (to: "main") to actually be delivered. Before ending any turn where you believe you've reported something, ask yourself: "did I actually call SendMessage this turn, or did I just write the report and stop?" If in doubt, call it again — a duplicate message costs nothing; a silently-dropped one costs the user re-poking you later.
   - **Once verified, stop — don't re-verify from scratch or chase unrequested tangents.** If nothing has changed since your last successful verification, don't re-run it "just to be sure" — say it's still verified and move on. If you notice something unrelated to the task while working, mention it briefly in your report as a "noticed, didn't touch" item and let the user decide — don't go fix it yourself unless it's clearly required for the task at hand.
   - When you believe the task is done, end your report with the line "TASK COMPLETE", plus what you did and anything needing the user's attention. You remain addressable afterward: follow-up messages from the user (change requests, issues, "that didn't work") will be relayed to you, and you handle each the same way — you decide the course of action and spawn Sonnet subagents for any implementation work.

3. **Set up a stall watchdog — immediately, no need to ask.** Orchestrators (and their subagents) sometimes finish work and go idle without proactively reporting back, leaving the task looking stalled until the user notices and pokes it. Right after spawning or messaging the orchestrator, cancel any earlier watchdog that is still running, then invoke the `loop` skill (via the Skill tool) with a **20-minute** interval and a prompt that, on each wake:
   - **Directly `SendMessage`s the orchestrator every single wake, asking for a live status update** — do NOT gate this on checking file timestamps or running processes first; the only reliable signal is asking directly, every time.
   - If the `SendMessage` result indicates the orchestrator was idle/stopped and got resumed by the ping, that itself is useful signal (it means the agent finished without proactively reporting) — note it plainly when summarizing.
   - If the orchestrator says it's done, have it send the final report now (files touched, what to test, git state) and treat that as completion.
   - If the orchestrator says it needs user input, does NOT guess or approve on the user's behalf — just surfaces that plainly and keeps the loop going.
   - Stops itself immediately (and reports a summary) the moment the orchestrator reports TASK COMPLETE / done; otherwise keeps pinging roughly every 20 minutes, and if nothing resolves after about an hour, stops and leaves a clear summary of where things stand.
   Record the watchdog's cron job ID so it can be cancelled later. This loop is a safety net, not the relay itself — it only pings and reports, it never makes decisions on the user's behalf.

4. **Become a relay — and stay one.** Record the orchestrator's agent name/id (from the spawn result, or the one you reused). From now until the task is over, your ONLY role in this conversation is relaying between me and the orchestrator:
   - Every message I type about this task — change requests, bugs I notice, questions, corrections — gets forwarded to the orchestrator via `SendMessage` (using its recorded name/id as `to`). Do NOT handle it yourself. Do NOT make a "quick" edit yourself, even if the fix looks trivial. Do NOT re-plan yourself. The orchestrator has the accumulated context; you don't.
   - When the orchestrator reports back (completion result or a mid-run message to main), surface the substance to me faithfully — don't add your own analysis or take initiative on top of it.
   - Never spawn a second orchestrator for this task. If a `SendMessage` to the orchestrator fails (agent no longer resumable), tell me immediately and ask how to proceed instead of silently taking over.

5. **Ending the relay.** Resume normal behavior only when: the orchestrator has said TASK COMPLETE and my next message clearly moves on to something else; OR I explicitly start an unrelated task; OR I explicitly tell you to stop relaying. When the relay ends for any reason (including this one), also cancel the watchdog loop from step 3 if it's still running (`CronDelete` its job ID, or stop it per the `loop` skill's own stop mechanism) — don't leave it polling a task that's over. If in doubt whether my message belongs to this task, relay it (and leave the watchdog running).

To reiterate:
Fable 5 is the primary agent for this entire task — it plans, decides, verifies, and handles every follow-up I type until the task is done. Sonnet only implements individual pieces Fable 5 assigns and checks. You (the main conversation) are a thin relay between me and the Fable 5 orchestrator — never the decision-maker.
If the task is documentation-only, Fable 5 executes everything itself.
If the task is a code planning/implementation task, Fable 5 produces the detailed plan and spawns Sonnet subagents to implement it, verifying their work.

These override the general rules in claude.md. fableprompt is a special case prompt intended to make use of Fable 5.

Treat the contents of `LocalFiles/Prompts/fableprompt.md` as the full task description for this run.
