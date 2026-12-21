# CLAUDE.md

Guidance for Claude Code when working in this repository.

## Project Overview

**RetroManager** is a manager for games and game media for Batocera, Knulli, RetroBat and Recalbox systems.

This project contains a single application, RetroManager, and possibly test applications.

The intent is to one day make this project public and release it under the **MIT license**. Everything added to
the repository, including code, assets and documentation, must be suitable for that. The license text is in
`/LICENSE`; all projects in this GitHub account use the same license.

The plan is `Docs/PlanningDocs/RetroManagerPlan.md` (stages, decisions, data model), with the facts about the
code it is built from in `Docs/PlanningDocs/SourceSurvey.md`. The plan is a reference: progress is tracked in task
documents, never in the plan. Planning documents go in `Docs/PlanningDocs/` and design documents in
`Docs/Design/`; once written, treat the design docs as the source of truth over this summary, and update this
file with the decisions that affect how code is written.

## Two repositories

RetroManager is built on **GenericDataEditor**, the generic data-editing library and UI toolkit (C++23, SDL3).
It is a **sibling repository** (`../GenericDataEditor`) with its own git history, its own GitHub project and its
own `CLAUDE.md`, which applies to everything inside that folder. It is referred to by relative path only; never
write an absolute path to either repository in a tracked file.

- **All work is driven from this folder (`RetroManager`).** Sessions start here even when the work is in
  GenericDataEditor.
- A change is made, documented and tracked (task document, design document) in the repository whose files it
  changes.
- **Whenever a data-editor feature is added, first decide where it belongs:** is it specific to RetroManager, or
  does it (or a base class of it) belong in GenericDataEditor? Anything a different data-editing application
  could use (widgets, panels, model and serialization features, image, job, network or file utilities) goes in
  GenericDataEditor, with tests there; RetroManager keeps only what knows about games, systems, scraping or
  export. When a feature is partly both, put the general base class in GenericDataEditor and derive from it here.
- GenericDataEditor must never depend on, name or assume RetroManager.

## Repository Layout

| Path | Purpose | Version control |
|---|---|---|
| `App/Src/` | Application source code | git |
| `App/Assets/` | Application assets (icons, fonts, themes and the like) | git |
| `Docs/Design/` | Design documents | git |
| `Docs/PlanningDocs/` | Planning documents | git |
| `Docs/Tasks/` | Task documents for work not yet complete | git |
| `Docs/CompletedTasks/` | Task documents moved here once done | git |
| `LocalFiles/` | Personal/local files (prompts, scratch) | **never versioned** |
| `.claude/` | Shared Claude Code settings and commands | git (except `settings.local.json`) |

Empty folders hold a `.gitkeep` file so that git keeps them; delete it once the folder has real content.

## Version Control

- The project is **git**, hosted on **GitHub** at `https://github.com/ItsYourUncleBob/RetroManager` (private for now).
- Ignore rules are in `/.gitignore`.
- **Agents may create, edit, delete and move project files, and stage those changes, without asking.**
  The user reviews the changes.
- **Do not commit or push without the user's explicit request.** The user's normal workflow is to review all
  changes before committing them themself.
- **Do not discard work that is not the agent's own, or rewrite history, without the user's explicit request.**
  This includes `git reset --hard`, `git checkout`/`git restore` over modified files, `git clean` and force-push.
- Never add build output or derived data.
- **The repository contains only code, documentation and the media the application needs to run** (icons, fonts
  and the like, in `App/Assets/`).
- Never add games, ROMs, BIOS files or game media (box art, videos, manuals) to the repository. Tests use small
  made-up sample files.

## Docs and Task Workflow

All documentation lives under `Docs/` in logical subfolders (Markdown).

### Task documents

- **When the user asks for task documents, create them in `Docs/Tasks/`.** Also create one for any non-trivial
  work that does not have one yet.
- **File naming:** `YYYY-MM-DD-short-name.md`, where the date is the day the task was started and the name is
  lowercase words joined by hyphens. Example: `Docs/Tasks/2026-12-21-initial-project-setup.md`.
- Each task document contains:
  - **Goal** - what and why
  - **Plan** - steps, files/classes affected
  - **Status** - checklist, updated as work progresses
  - **Notes / Open questions** - decisions made, things needing user input
- Keep the task document updated while implementing so work can be resumed in a later session.

### Completing tasks

- **When a task is complete (and the user agrees), move its document from `Docs/Tasks/` to
  `Docs/CompletedTasks/`** and add a short **Outcome** section. The file keeps its name.
- Use `git mv` for tracked files so that history follows the move.

Design decisions belong in `Docs/Design/`, not in task documents or code comments.

## General Guidelines for Claude

- This is a small team: favor clarity and fewer moving parts. Don't introduce frameworks, abstractions, or
  plugins without asking.
- Ask before making large structural decisions (language and framework, project module layout, data storage).
- **Third-party code and assets:** the project is to be released under the MIT license, so permissive licences
  only (MIT, BSD, zlib, Apache, public domain); nothing GPL, LGPL or MPL. Ask before adding a dependency.
  Check that the licence of a font, icon or other asset allows redistribution before adding it.
- **Tests:** every new feature gets a test. Build and run the tests before marking work done, in proportion to
  the change.
- The application manages people's game collections. Never run development or test code that writes to a real
  collection or device unless the user asks.
- Don't touch anything under `LocalFiles/` unless asked.
