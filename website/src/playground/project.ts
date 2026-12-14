import { deflateSync, inflateSync, strFromU8, strToU8, zipSync } from 'fflate';
import type { Project, ProjectFile } from './types';

const MAX_HASH = 120_000;

function bytesToBase64Url(bytes: Uint8Array): string {
  let binary = '';
  const chunk = 0x8000;
  for (let i = 0; i < bytes.length; i += chunk) {
    binary += String.fromCharCode(...bytes.subarray(i, i + chunk));
  }
  return btoa(binary).replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');
}

function base64UrlToBytes(value: string): Uint8Array {
  const b64 = value.replace(/-/g, '+').replace(/_/g, '/');
  const padded = b64 + '='.repeat((4 - (b64.length % 4)) % 4);
  const binary = atob(padded);
  const out = new Uint8Array(binary.length);
  for (let i = 0; i < binary.length; i++) out[i] = binary.charCodeAt(i);
  return out;
}

export function encodeProject(project: Project): string {
  const json = JSON.stringify(project);
  const compressed = deflateSync(strToU8(json), { level: 9 });
  return bytesToBase64Url(compressed);
}

export function decodeProject(encoded: string): Project | null {
  if (!encoded || encoded.length > MAX_HASH) return null;
  try {
    const bytes = base64UrlToBytes(encoded);
    const json = strFromU8(inflateSync(bytes));
    const parsed = JSON.parse(json) as Project;
    if (!parsed || typeof parsed.name !== 'string' || !Array.isArray(parsed.files)) return null;
    const files = parsed.files.filter(
      (f): f is ProjectFile =>
        !!f && typeof f.path === 'string' && typeof f.content === 'string',
    );
    if (files.length === 0) return null;
    const entry = files.some((f) => f.path === parsed.entry) ? parsed.entry : files[0].path;
    return { name: parsed.name || 'Shared project', entry, files };
  } catch {
    return null;
  }
}

export function projectFromHash(hash: string): Project | null {
  const clean = hash.replace(/^#/, '');
  if (!clean) return null;
  const params = new URLSearchParams(clean);
  const data = params.get('p');
  return data ? decodeProject(data) : null;
}

export function buildShareUrl(project: Project): string {
  const encoded = encodeProject(project);
  const url = new URL(window.location.href);
  url.hash = new URLSearchParams({ p: encoded }).toString();
  return url.toString();
}

export function cloneProject(project: Project): Project {
  return {
    name: project.name,
    entry: project.entry,
    files: project.files.map((f) => ({ ...f })),
  };
}

export function sanitizePath(raw: string): string | null {
  const trimmed = raw.trim().replace(/^\/+/, '');
  if (!trimmed) return null;
  if (trimmed.includes('..') || trimmed.includes('\\')) return null;
  const parts = trimmed.split('/').filter(Boolean);
  if (parts.length === 0) return null;
  if (!/\.[A-Za-z0-9]+$/.test(parts[parts.length - 1])) parts[parts.length - 1] += '.cmltn';
  return parts.join('/');
}

export function nextFileName(project: Project, base = 'lib/module'): string {
  let candidate = base.endsWith('.cmltn') ? base : `${base}.cmltn`;
  let i = 2;
  while (project.files.some((f) => f.path === candidate)) {
    candidate = `${base.replace(/\.cmltn$/, '')}${i}.cmltn`;
    i++;
  }
  return candidate;
}

export function downloadProject(project: Project): void {
  const payload: Record<string, Uint8Array> = {};
  payload['.cmlroot'] = strToU8('');
  for (const file of project.files) {
    payload[file.path] = strToU8(file.content);
  }
  const zipped = zipSync(payload, { level: 6 });
  const blob = new Blob([zipped], { type: 'application/zip' });
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  const slug = project.name.toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/^-|-$/g, '') || 'camelthon-project';
  a.href = url;
  a.download = `${slug}.zip`;
  document.body.appendChild(a);
  a.click();
  a.remove();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
}

interface LineScan {
  inString: boolean;
  braceDelta: number;
}

function scanLine(line: string, inString: boolean): LineScan {
  let i = 0;
  let braceDelta = 0;
  let comment = false;
  while (i < line.length) {
    const ch = line[i];
    if (inString) {
      if (ch === '\\') {
        i += 2;
        continue;
      }
      if (ch === '"') inString = false;
      i++;
      continue;
    }
    if (comment) break;
    if (ch === '#') {
      comment = true;
      i++;
      continue;
    }
    if (ch === '"') {
      inString = true;
      i++;
      continue;
    }
    if (ch === '{') braceDelta++;
    else if (ch === '}') braceDelta--;
    i++;
  }
  return { inString, braceDelta };
}

export function formatSource(source: string, tabSize: number): string {
  const indentUnit = ' '.repeat(tabSize);
  const lines = source.replace(/\r\n?/g, '\n').split('\n');
  const out: string[] = [];
  let depth = 0;
  let inString = false;

  for (const raw of lines) {
    if (inString) {
      out.push(raw);
      inString = scanLine(raw, inString).inString;
      continue;
    }
    const content = raw.replace(/[ \t]+$/, '').replace(/^[ \t]+/, '');
    if (content === '') {
      out.push('');
      continue;
    }
    const scan = scanLine(content, inString);
    const lineDepth = content.startsWith('}') ? Math.max(0, depth - 1) : depth;
    out.push(indentUnit.repeat(lineDepth) + content);
    depth = Math.max(0, depth + scan.braceDelta);
    inString = scan.inString;
  }

  while (out.length > 0 && out[0].trim() === '') out.shift();
  while (out.length > 0 && out[out.length - 1].trim() === '') out.pop();
  return `${out.join('\n')}\n`;
}

export function downloadText(filename: string, text: string, type = 'text/plain'): void {
  const blob = new Blob([text], { type });
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  a.href = url;
  a.download = filename;
  document.body.appendChild(a);
  a.click();
  a.remove();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
}
