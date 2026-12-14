// Single-source project metadata for the website.
// Version is read from the repository root VERSION file at build time so it
// can never drift from the toolchain's `cln version`.
import versionRaw from '../../../VERSION?raw';

export const version = versionRaw.trim();

// Optional repository URL. Only set via the environment; never invented.
export const repoUrl = process.env.CAMELTHON_REPO_URL ?? '';

// Site URL used for absolute links/metadata.
export const siteUrl = process.env.SITE_URL ?? 'https://camelthon.example';

export const hasRepo = repoUrl.length > 0;
