// @ts-check
import { defineConfig } from 'astro/config';
import starlight from '@astrojs/starlight';
import sitemap from '@astrojs/sitemap';

// Site URL: override with SITE_URL at build time. The default uses the
// RFC 2606 reserved `.example` TLD so nothing is claimed as a live domain.
const site = process.env.SITE_URL || 'https://camelthon.example';

// Optional repository URL. Only rendered when explicitly provided, so the
// site never displays an invented GitHub link.
const repoUrl = process.env.CAMELTHON_REPO_URL || '';

const social = repoUrl
  ? [{ icon: 'github', label: 'GitHub', href: repoUrl }]
  : [];

export default defineConfig({
  site,
  integrations: [
    starlight({
      title: 'Camelthon',
      pagefind: false,
      components: {
        Search: './src/components/Search.astro',
      },
      description:
        'Camelthon is a small, indentation-based programming language with optional type annotations, its own lexer, parser, interpreter, native code generator, runtime and package manager.',
      logo: {
        src: './src/assets/logo.svg',
        alt: 'Camelthon',
      },
      favicon: '/favicon.svg',
      social,
      customCss: ['./src/styles/theme.css'],
      lastUpdated: true,
      pagination: true,
      expressiveCode: {
        themes: ['catppuccin-mocha', 'catppuccin-latte'],
        styleOverrides: { borderRadius: '0.5rem' },
        shiki: {
          langAlias: { cmltn: 'python', camelthon: 'python' },
        },
      },
      head: [
        { tag: 'meta', attrs: { property: 'og:type', content: 'website' } },
        { tag: 'meta', attrs: { name: 'theme-color', content: '#1e1e2e' } },
        { tag: 'meta', attrs: { name: 'generator', content: 'Astro' } },
      ],
      sidebar: [
        {
          label: 'Introduction',
          items: [
            { label: 'Overview', slug: 'introduction' },
            { label: 'Philosophy', slug: 'introduction/philosophy' },
            { label: 'Architecture', slug: 'introduction/architecture' },
          ],
        },
        {
          label: 'Getting started',
          items: [
            { label: 'Installation', slug: 'getting-started/installation' },
            { label: 'First program', slug: 'getting-started/first-program' },
            { label: 'Project structure', slug: 'getting-started/project-structure' },
            { label: 'Configuration', slug: 'getting-started/configuration' },
          ],
        },
        {
          label: 'Language',
          items: [
            { label: 'Syntax', slug: 'language/syntax' },
            { label: 'Variables', slug: 'language/variables' },
            { label: 'Types', slug: 'language/types' },
            { label: 'Operators', slug: 'language/operators' },
            { label: 'Conditions', slug: 'language/conditions' },
            { label: 'Loops', slug: 'language/loops' },
            { label: 'Functions', slug: 'language/functions' },
            { label: 'Input & output', slug: 'language/input-output' },
            { label: 'Error handling', slug: 'language/error-handling' },
          ],
        },
        {
          label: 'Modules',
          items: [
            { label: 'uses', slug: 'modules/uses' },
            { label: 'modded', slug: 'modules/modded' },
            { label: 'Imports', slug: 'modules/imports' },
            { label: 'Dependencies', slug: 'modules/dependencies' },
          ],
        },
        {
          label: 'Runtime',
          items: [
            { label: 'Interpreter', slug: 'runtime/interpreter' },
            { label: 'Compiler', slug: 'runtime/compiler' },
            { label: 'Standard library', slug: 'runtime/standard-library' },
            { label: 'System commands', slug: 'runtime/system-commands' },
          ],
        },
        {
          label: 'Tutorials',
          items: [
            { label: 'Learning path', slug: 'tutorials' },
            { label: 'First program', slug: 'tutorials/first-program' },
            { label: 'Variables & types', slug: 'tutorials/variables-and-types' },
            { label: 'Conditions & loops', slug: 'tutorials/conditions-and-loops' },
            { label: 'Functions', slug: 'tutorials/functions' },
            { label: 'Multiple files', slug: 'tutorials/multiple-files' },
            { label: 'Native programs', slug: 'tutorials/native-programs' },
          ],
        },
        {
          label: 'Tooling',
          items: [
            { label: 'CLI', slug: 'tooling/cli' },
            { label: 'Formatter', slug: 'tooling/formatter' },
            { label: 'Testing', slug: 'tooling/testing' },
            { label: 'Debugging', slug: 'tooling/debugging' },
          ],
        },
        {
          label: 'Advanced',
          items: [
            { label: 'Memory management', slug: 'advanced/memory-management' },
            { label: 'Concurrency', slug: 'advanced/concurrency' },
            { label: 'FFI', slug: 'advanced/ffi' },
            { label: 'WebAssembly', slug: 'advanced/webassembly' },
          ],
        },
        {
          label: 'Frameworks',
          items: [
            { label: 'GUI', slug: 'frameworks/gui' },
            { label: 'Mobile', slug: 'frameworks/mobile' },
            { label: 'Networking', slug: 'frameworks/networking' },
            { label: 'Database', slug: 'frameworks/database' },
            { label: 'Graphics', slug: 'frameworks/graphics' },
            { label: 'Audio', slug: 'frameworks/audio' },
            { label: 'Game development', slug: 'frameworks/game-development' },
          ],
        },
        {
          label: 'Reference',
          items: [
            { label: 'Syntax reference', slug: 'reference/syntax-reference' },
            { label: 'Diagnostics', slug: 'reference/diagnostics' },
            { label: 'Platform support', slug: 'reference/platform-support' },
            { label: 'FAQ', slug: 'reference/faq' },
          ],
        },
        {
          label: 'Resources',
          items: [
            { label: 'Changelog', slug: 'resources/changelog' },
            { label: 'Roadmap', slug: 'resources/roadmap' },
            { label: 'Contributing', slug: 'resources/contributing' },
            { label: 'Development', slug: 'resources/development' },
            { label: 'API reference', slug: 'resources/api-reference' },
            { label: 'Downloads', slug: 'resources/downloads' },
            { label: 'Community', slug: 'resources/community' },
          ],
        },
      ],
    }),
    sitemap(),
  ],
});
