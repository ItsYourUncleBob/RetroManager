# Implementation Plan

Started and completed 2026-12-21.

## Goal

Produce a staged plan for combining BatoceraManager and RetroScraper into one application, RetroManager, built on
an SDL3-based generic data-editing library instead of Qt, in two repositories (GenericDataEditor and
RetroManager). Each stage is to end with something runnable. The plan is the reference later sessions implement
from.

## Plan

1. Survey the existing code: BatoceraManager and its utility library, RetroScraper, and the generic data library
   and UI toolkit the new library is branched from.
2. Interview the user on everything the request left open.
3. Write the plan and record the survey facts it depends on.

## Status

- [x] Survey of BatoceraManager and its library (data model, features, export behaviour, image reading, Qt use)
- [x] Survey of RetroScraper (data model, scrape cache on-disk format, scraping flow, mixes, publishing)
- [x] Survey of the generic data library (modules, class markup, model, UI toolkit, dependencies and licences,
      what must be cut, build and tests)
- [x] Interview: 21 questions, all answered
- [x] Plan written and finalised with the answers
- [x] `CLAUDE.md` updated: the two repositories, and where a data-editor feature belongs

## Notes / Open questions

- The surveys were made by reading source; nothing was built or run.
- The scrape cache format was checked against the headers and first records of a real cache copy; full
  verification is the first task of the scraper stage.
- Nothing is open. The answers to the interview are recorded in section 12 of the plan.

## Outcome

- `Docs/PlanningDocs/RetroManagerPlan.md`: goal and scope, decisions, repository layouts, the merged project data
  model, destinations, eleven stages with exit demonstrations, risks.
- `Docs/PlanningDocs/SourceSurvey.md`: the facts about the existing code that the plan relies on.
- Stage 1 (the library and TestDataEditor) is tracked in the GenericDataEditor repository, in
  `Docs/CompletedTasks/2026-12-21-library-and-test-data-editor.md` (completed 2026-12-21). Later stages each get a task document in the
  repository they change when they start.
