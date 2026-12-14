# Camelthon Developer Platform

The official website for Camelthon: documentation, a landing page, an examples
gallery, and a multi-file Playground UI. Built with Astro and Starlight and
deployed as static files.

## Requirements

- Node.js 20+ (the project was built with Node 24)
- npm
- The repository root `VERSION` file (read at build time)

## Commands

```sh
npm install
npm run dev       # local dev server
npm run build     # static build to dist/
npm run preview   # preview the build
```

## Configuration

Both variables are optional and read at build time:

| Variable | Default | Purpose |
| --- | --- | --- |
| `SITE_URL` | `https://camelthon.example` | Canonical URL for sitemap and Open Graph metadata |
| `CAMELTHON_REPO_URL` | empty | Adds repository links; hidden when unset so no URL is invented |

```sh
SITE_URL=https://example.org npm run build
```

## What is included

- `/` — landing page with verified code/output and a backend status table.
- `/playground/` — CodeMirror-based multi-file editor with examples, zip
  download, share links (`#p=...`), settings, and an honest runtime adapter.
- `/examples/` — gallery generated from the repository's real `examples/` and
  `std/` sources, with deep links into the Playground.
- `/docs` pages — 57 documentation pages plus a custom 404, sourced from MDX.
- Search — a custom index at `/search-index.json` and a modal UI
  (`Ctrl`/`Cmd`+`K`). Pagefind is disabled because no Android/ARM64 binary is
  available on this host.
- Sitemap, robots.txt, favicon, and Open Graph artwork.

The displayed version is imported from `../VERSION`, so it cannot drift from
`cln version`.

## Playground scope

The Playground edits, formats, shares, and downloads projects. It does **not**
execute Camelthon in the browser in this build: the toolchain is a native C
program with POSIX dependencies and no WASI/emscripten runtime is bundled. The
Run action reports this clearly instead of simulating output.

The in-browser **Format** action normalizes indentation and trailing whitespace;
for guaranteed output, use `cln fmt` locally.

## Project layout

```text
website/
├── astro.config.mjs        # site URL, sidebar, integrations, syntax themes
├── public/                 # favicon, robots.txt, og.svg
├── src/
│   ├── components/         # header, footer, search, shared UI
│   ├── content/docs/       # MDX documentation (57 pages + 404)
│   ├── data/project.ts     # version and optional repo URL
│   ├── layouts/            # landing layout
│   ├── pages/              # index, playground, examples, search index
│   ├── playground/         # editor, runtime adapter, share/zip helpers
│   └── styles/theme.css    # Catppuccin Mocha/Latte tokens
└── dist/                   # static build output
```

## Verification

```sh
npm run build
# [build] 61 page(s) built
# dist/404.html present
# dist/search-index.json excludes the 404 entry

cd ..
make test
# Results: 108 passed, 0 failed
```
