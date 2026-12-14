import type { APIRoute } from 'astro';
import { getCollection } from 'astro:content';

// Build-time full-text index for the documentation. Pagefind cannot run on this
// build host (no Android/ARM64 binary), so we generate a compact JSON index and
// ship a small client-side search UI that consumes it.
function stripMarkdown(md: string): string {
  return md
    .replace(/```[\s\S]*?```/g, ' ')
    .replace(/~~~[\s\S]*?~~~/g, ' ')
    .replace(/import\s+[^\n]+/g, ' ')
    .replace(/!\[[^\]]*\]\([^)]*\)/g, ' ')
    .replace(/\[([^\]]*)\]\([^)]*\)/g, '$1')
    .replace(/<[^>]+>/g, ' ')
    .replace(/:::.*$/gm, ' ')
    .replace(/[#>*_`~|]/g, ' ')
    .replace(/[{}]/g, ' ')
    .replace(/\s+/g, ' ')
    .trim();
}

function urlForId(id: string): string {
  let slug = id.replace(/\.(md|mdx)$/i, '');
  slug = slug.replace(/\/index$/i, '').replace(/^index$/i, '');
  return slug ? `/${slug}/` : '/';
}

export const GET: APIRoute = async () => {
  const docs = await getCollection('docs');
  const items = docs
    .filter((entry) => urlForId(entry.id) !== '/404/')
    .map((entry) => {
      const body = typeof entry.body === 'string' ? entry.body : '';
      return {
        title: String(entry.data.title ?? ''),
        description: String(entry.data.description ?? ''),
        url: urlForId(entry.id),
        text: stripMarkdown(body).slice(0, 8000),
      };
    });
  // Stable ordering keeps diffs and cached responses predictable.
  items.sort((a, b) => a.url.localeCompare(b.url));
  return new Response(JSON.stringify(items), {
    headers: { 'Content-Type': 'application/json; charset=utf-8' },
  });
};
