# Improving the Local Deep-Research Skill — Research Report

*2026-07-02 · 648 subagents · 13.6M subagent tokens · 104 sources fetched · 289 deduped findings (19 adversarially verified, 28 contested/discarded) · run wf_3cf3c8b4*

**Methodology caveat:** the verification tail and the gap round were killed by the monthly
API spend limit, so most findings below carry single-source confidence rather than the
intended 2-vote verification. Verified findings are marked **[V]**. Claims marked with
sources were all extracted from actually-fetched pages, never model memory.

## Executive summary

The architecture the local skill already has — frontier orchestrator, cheap high-volume
workers, structured condensed returns, per-claim adversarial verification, fetched-page-only
citations — matches the validated state of the art almost exactly [1][2][9]. The research
surfaced five things worth changing: (1) **depth is actively harmful past a point** — factual
accuracy degrades ~42% as tool-call depth scales from 2 to 150, so cap per-agent depth and
spend the budget on verification instead [11]; (2) **SEO-bias needs an explicit counter** in
searcher prompts [3]; (3) **citation URL health-checking is nearly free and cuts dead
citations 6–79×** [12]; (4) **outline-first synthesis** measurably improves organization
(+25%) and coverage (+10%) [13]; (5) adopt Anthropic's **five-axis self-rubric** as a final
report gate [4]. All five are now folded into the skill/commands.

## What the evidence says

### Architecture (validated, keep)

- **[V]** Orchestrator-worker with isolated workers that never talk to each other is
  Anthropic's production design; lead plans/synthesizes, 3–5 workers execute [1].
- **[V]** Tiering is the production norm: Opus orchestrator + Sonnet workers (Anthropic) [2];
  GPT-Researcher's two-tier cheap/frontier split (~$0.10/task average) [5]; STORM uses cheap
  models for conversation simulation, strong models for outline/writing [6]; MA-RAG ablations
  show model capacity matters most at the synthesis stage — cheap models suffice for
  planning/extraction [7]. Frontier-only-for-synthesis is also supported by the 17–40% vs
  83–100% cited-report success gap between open-source and frontier models [8].
- **[V]** Multi-agent beat single-agent by >90% on Anthropic's internal evals, BUT token
  usage explains ~80% of the variance — the win comes from spending more tokens across
  independent context windows (~15× chat cost), and it only holds for breadth-first
  parallelizable tasks [9][10]. Tightly-coupled tasks are an anti-pattern [10].
- Condensed-return artifacts (subagents return structured summaries, never raw pages) is a
  canonical pattern [1]; Search-o1's "Reason-in-Documents" compression step improves both
  token cost and decision quality [16].

### Failure modes (the new lessons)

- **Depth backfires.** Factual accuracy drops ~42% on average scaling from 2 → 150 tool
  calls while link validity stays >92% — the bottleneck is synthesis under information
  overload, not retrieval [11]. Citation *quantity* inversely correlates with factual
  accuracy [11]. Hallucinations are 48–78% of deep-research errors and worsen with context
  length [17].
- **Surface citation metrics lie.** Frontier systems keep >94% link validity and >80%
  relevance while scoring only 39–77% on claim-level fact checks [11]; Gemini 2.5 Pro Deep
  Research topped DRBench quality while having the *highest* citation-hallucination rate
  (13.3%) [18]. Some models fabricate 100% of their non-resolving URLs [12].
- **SEO bias is systemic**: agents prefer content farms over authoritative-but-lower-ranked
  sources (academic PDFs, expert blogs) unless explicitly countered [3].
- **Misinformation by omission**: OpenAI Deep Research produced tables that looked complete
  but silently dropped 11/45 products; omissions are invisible in the output [19]. Reports
  must state coverage against explicit success criteria.
- **Parametric-memory fallback is real**: search-enabled models lose 27.7pp on post-cutoff
  material — enforcing fetched-page-only citations (already a hard rule locally) is the
  correct counter [20].
- **Corroboration can beat accuracy**: OAIDR preferred Reddit corroboration over a complete
  authoritative dataset [19] — verification lenses should weight source authority, not
  vote-counting alone.

### Verification design

- Atomic-claim decomposition + per-claim retrieval + per-claim verdict is the standard
  (FActScore/SAFE/VeriScore) [21]; collapsing decomposition+verification into one LLM pass
  fails (0.33 Pearson vs. proper pipeline) [21] — the local per-claim skeptic fan-out is right.
- **[V]** VERISCORE lesson: verify only *verifiable* claims — verifying everything unfairly
  burns budget on hypotheticals [22]. The local loadBearing/perishable filter implements this.
- Chain-of-Verification's key mechanism is **independence**: verifiers must answer without
  seeing the draft, else they confirm rather than challenge [23]. The local "do NOT rely on
  the finder's sources alone" rule matches; keep verifiers blind to the finder's reasoning.
- URL health-checking with self-correction cuts non-resolving citations 6–79×, to <1% [12] —
  and locally it's a zero-LLM-cost `curl` pass.

### Synthesis & evaluation

- **[V]** Outline-first (STORM): +25% "organized", +10% "broad coverage" vs. no-outline RAG
  baseline, per expert human eval [13]. Two-phase outline (draft from knowledge → refine from
  evidence) beats single-pass [13].
- GPT-Researcher's synthesis contract: minimum length, required numbers/facts, sources listed,
  and *"derived ONLY from the given information"* [5] — mirrors the local evidence-only rule.
- **[V]** Anthropic's five-axis LLM-judge rubric for research reports: factual accuracy,
  citation accuracy, completeness, source quality, tool efficiency [4]; plus the three-check
  groundedness pattern (claim-source support, key-fact coverage, source authority) [14].
  Grader strictness dominates measured quality (fixing rigid graders moved a score 42%→95%)
  [15] — keep self-checks criteria-based, not format-nitpicking.
- Effort scaling (Anthropic): 1 agent for simple lookups, 2–4 for comparisons, 10+ only for
  genuinely complex research; over-spawning is a documented failure mode [4].

## Changes applied to the local skill (this session)

| # | Change | Where |
|---|---|---|
| 1 | Anti-SEO source-quality line in sweep prompts | workflow-template.md |
| 2 | Depth cap rule: don't add search depth, add verification; extractors stay 1-page | SKILL.md |
| 3 | Outline-first synthesis + coverage-vs-criteria statement in the report contract | SKILL.md |
| 4 | Zero-cost `curl` URL-health pass over all cited URLs before delivering | research.md |
| 5 | Five-axis self-rubric as the final report gate | research.md |

Already in place before this research (independently validated by it): tiered delegation,
structured condensed returns, per-claim blind adversarial verification, fetched-page-only
citations, effort-scaled fleet sizes, resource caps, crash-safe checkpoints.

## Open questions (gap round was cut by the spend limit)

- Quantitative ablation of 2-vote vs 3-vote verification value per token spent.
- Whether a dedicated CitationAgent pass [1] adds value over inline sourceUrls + URL-health.
- Adaptive per-query routing (retrieval-depth routers cut tokens 26% with no quality loss
  [24]) as a future upgrade to the fixed scale table.

## Sources (fetched; key subset)

1. anthropic.com/engineering/multi-agent-research-system (+ theaiengineer.substack.com, bytebytego.com, fountaincity.tech, simonwillison.net analyses)
2. blog.bytebytego.com/p/how-anthropic-built-a-multi-agent
3. anthropic.com/engineering/multi-agent-research-system (source-selection failure mode)
4. anthropic.com/engineering/multi-agent-research-system (rubric; effort scaling)
5. github.com/assafelovic/gpt-researcher · docs.gptr.dev
6. github.com/stanford-oval/storm · deepwiki.com/stanford-oval/storm
7. arxiv.org/html/2505.20096v2 (MA-RAG)
8. arxiv.org/pdf/2506.12594 (survey of 80+ implementations)
9. arxiv.org/abs/2604.02460 · theaiengineer.substack.com (token-variance analysis)
10. fountaincity.tech blueprint analysis; Anthropic engineering blog
11. arxiv.org/abs/2605.06635 · arxiv.org/pdf/2605.06635 (citation-faithfulness study, 14 LLMs × 130 queries)
12. arxiv.org/abs/2604.03173 (URL hallucination + urlhealth intervention)
13. arxiv.org/abs/2402.14207 (STORM) · arxiv.org/pdf/2408.15232 (Co-STORM)
14. anthropic.com/engineering/demystifying-evals-for-ai-agents
15. anthropic.com/engineering/demystifying-evals-for-ai-agents (CORE-Bench grader case)
16. arxiv.org/html/2506.18096v2 (2026 deep-research agent survey)
17. arxiv.org/pdf/2604.14683 (DR³-Eval)
18. arxiv.org/abs/2604.03173 (Gemini DR citation-hallucination finding)
19. futuresearch.ai/oaidr-feb-2025 (OAIDR failure analysis)
20. arxiv.org/pdf/2604.03159 (parametric-memory reliance; two-stage citation pipeline)
21. arxiv.org/html/2505.16973v1 (VeriFastScore; joint-pass failure)
22. arxiv.org/pdf/2406.19276 (VERISCORE)
23. aclanthology.org/2024.findings-acl.212.pdf (Chain-of-Verification)
24. arxiv.org/html/2606.02581v1 (retrieval-depth routing)

Full evidence (289 findings incl. per-finding source URLs, 28 contested claims, 278 gap
notes) preserved in the workflow result; harvest snapshot was research-checkpoint-harvest.json.
