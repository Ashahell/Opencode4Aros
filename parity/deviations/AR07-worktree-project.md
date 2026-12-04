# AR07: the worktree page finds its project through /api/location

TypeScript: `packages/app/src/home/model.ts` refreshes worktrees for a project the app already holds from its
project list (`sync.worktrees.refresh(projectID)`).

AROS: the Worktrees page takes the project of the selected session, else the chosen project, else the deepest
known project for the current folder. When none is known yet (a folder opened for the first time), it asks
`GET /api/location?location[directory]=` for the folder's project and then lists `GET /api/worktree?projectID=`.

Reason: the AROS app does not load every project's details at start, to keep start-up short on slow links, so a new
folder's project id may not be known when the page opens.
