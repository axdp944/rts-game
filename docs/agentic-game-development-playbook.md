# Agentic Game Development Playbook

Use this playbook to start a game project or run a development sprint with an agent. It applies to any genre, engine, or team size. Give the agent this file, the current project charter, and the latest decision record. If those project records are missing, draft them with assumptions clearly marked and use them to plan the smallest playable increment that can answer an important question.

## 1. Define the product charter

Write the player fantasy in one sentence. Pick the experiences the game should create and rank them as an **aesthetic tiebreaker**. Choose the order for this project. For example, a cooperative puzzle game might put fellowship ahead of challenge when a harder puzzle would crowd out collaboration. Record a concrete conflict and show how the order resolves it.

Use **Mechanics, Dynamics, and Aesthetics (MDA)** to make a design claim testable. Mechanics are the rules and systems. Dynamics are the behaviors that emerge as players and systems interact. Aesthetics are the player experiences those behaviors produce. Start with the desired experience, identify the player behavior that would support it, then propose a rule that could produce that behavior. Verify the chain in the opposite direction during play. [Hunicke, LeBlanc, and Zubek, MDA](https://aaai.org/papers/ws04-04-001-mda-a-formal-approach-to-game-design-and-game-research/)

Write a short ranked list of **pillars** that describe what the game must deliver consistently. For each pillar, state the design commitment, an observable player behavior, and a failure that should trigger review. Add anti-goals for outcomes that would undermine the game. Set thresholds after you have a baseline or a specific reason to use one. Use the aesthetic order to resolve experience tradeoffs and the pillars to judge whether a feature belongs in the game.

## 2. Frame the sprint and research the riskiest assumption

State the player-facing claim, the pillar it supports, what happens today, and the decision the work will inform. For a new feature, the baseline can be a simpler variant or a scenario with the feature disabled. Decide what evidence would make you keep, revise, or cut the proposal before implementation.

Match the research method to the question.

- **Engine and tooling.** Consult primary documentation for the installed version. Verify uncertain APIs, export behavior, and performance constraints with a small runnable spike on the relevant platform.
- **Simulation and balance.** State assumptions, units, and constraints. Compare models with controlled inputs and test edge cases, retries, and long runs where the system warrants them.
- **Player experience.** Observe a baseline, test competing variants, and record where players hesitate, misunderstand feedback, or choose differently. Use prototypes for expensive or uncertain interaction designs.

Keep a short research record with the question, options, sources or probes, findings, confidence, decision, and what would reopen it. Expand the brief when failure would be expensive or irreversible. End the research once the evidence supports a bounded next step.

## 3. Agree on contracts, then assign work

Set shared boundaries before concurrent implementation. Define the producer and consumer, authoritative state, inputs and outputs, units and timing, failure behavior, and examples. Include versioning or migration when existing saves or content depend on the boundary. Validate a representative example before assigning dependent work.

The coordinator records each work item's dependencies, write scope, acceptance checks, and owner. Give concurrent work disjoint write scopes or isolated workspaces. Assign one integrator to shared scenes, configuration, or generated assets when concurrent writes would conflict. When a contract changes, record the reason, update the examples, notify affected owners, and rerun dependent checks.

A single agent can follow the same sequence for a small sprint. Where independent review is available, give the reviewer read-only access to the implementation and ask them to reproduce the checks. Implementation owners resolve failures and the reviewer verifies the fix. Record who performed the review in the handoff.

## 4. Build a harness the next agent can run

Start with one command or documented entry point that loads a known scenario. Record the build or revision, environment, scenario version, initial state, seed where supported, player inputs, and relevant outcomes. Prefer named fixtures and structured evidence. Use invariant or tolerance checks for systems that cannot replay exactly. Capture screenshots, video, audio, or performance traces when the sprint claim depends on them.

Grow the harness around risks you encounter:

| Layer | Evidence to collect |
| --- | --- |
| Build and content | Launch or export smoke check, schema and reference validation, and asset provenance where it applies. |
| Rules and integration | Invariants, representative edge cases, state transitions, compatibility, and end-to-end checks at shared boundaries. |
| Performance and stability | Benchmarks on representative presets and hardware, plus soak tests for accumulated state or resource leaks. |
| Presentation | Fixed views or recordings tied to the scenario and state, with inspection of readability, timing, and audio where relevant. |
| Decisions and degenerate strategies | Same-start runs that vary one choice or behavior. Check for dominant strategies, choices that arrive too late, and intended tradeoffs that disappear. |
| Independent and human review | Reproduce technical claims. Observe players and ask what they expected, noticed, and understood. |

Automation can show whether a choice changed an outcome or whether a cue appeared on time. Human playtests provide evidence about whether the choice felt worthwhile and the cue made sense. Record sample size, conditions, and variation between players. If a sprint depends on human evidence and it is pending, record that status at the decision gate.

## 5. Decide and hand off

Compare the build with the baseline and the sprint's criteria. Use the tiebreaker if the evidence shows a genuine conflict between desired experiences. Record the decision as **keep**, **revise**, **cut**, or **investigate**, with the evidence, open risks, and the next action. Keep the charter and current contracts in a stable project location. Preserve past decisions so a future agent can recover why a tradeoff was made.

### Copyable project and sprint template

```text
PROJECT CHARTER
Player fantasy
Aesthetic priorities in order, with a concrete tiebreaker example
Ranked pillars, observable evidence, and failure conditions
Anti-goals and any baseline-backed thresholds

SPRINT BRIEF
Player-facing claim and supporting pillar
Intended aesthetic, expected dynamic, proposed mechanic
Baseline and riskiest assumption
Research question, method, and evidence that would change the decision
Shared contracts, dependencies, owners, and write scopes
Scenario, repeatable run instructions, and acceptance criteria

SPRINT CLOSEOUT
Build, environment, scenario, and evidence locations
Technical verification and reviewer
Human playtest observations or pending status
Decision and rationale
Open risks, next action, and owner
```
