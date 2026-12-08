import { readFile, writeFile, readdir } from 'node:fs/promises';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

// No dependencies or network: run node Tools/Documentation/BuildContentHandoff.mjs.
const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');
const sources = [
  { id: 'guide', file: 'ContentProgrammerHandoff.md', label: '작업 가이드', title: '콘텐츠 개발 인수인계', note: '첫 실행부터 기능 제작, 디버깅과 협업까지', number: '01' },
  { id: 'prefabs', file: 'ContentPrefabCatalog.md', label: '프리팹 사전', title: '프리팹 목록과 사용법', note: '기본 부품 · 조합 세트 · 층별 전용 자산', number: '02' },
  { id: 'validation', file: 'ContentHandoffValidation.md', label: '검증 기록', title: '실제 빌드·Play 검증', note: '통과한 경로와 아직 해결되지 않은 문제', number: '03' },
];
const escape = value => String(value).replace(/[&<>"']/g, char => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[char]));
const slug = value => value.toLowerCase().replace(/[^\p{L}\p{N}\p{M}_\- ]/gu, '').replace(/ /g, '-');
const linkTarget = (href, doc) => {
  if (href.startsWith('#')) return `#${doc.id}--${href.slice(1)}`;
  const [file, anchor] = href.split('#');
  const target = sources.find(source => source.file === file);
  return target ? `#${target.id}${anchor ? `--${anchor}` : ''}` : href;
};
function inline(text, doc) {
  const stash = [];
  const token = html => `\u0000${stash.push(html) - 1}\u0000`;
  text = text.replace(/`([^`]+)`/g, (_, code) => token(`<code>${escape(code)}</code>`));
  text = text.replace(/\[([^\]]+)\]\(([^)]+)\)/g, (_, label, href) => {
    const target = linkTarget(href, doc);
    if (/^(?:javascript|data):/i.test(target)) throw new Error(`Unsupported link: ${href}`);
    return token(`<a href="${escape(target)}">${inline(label, doc)}</a>`);
  });
  text = escape(text).replace(/\*\*(.+?)\*\*/g, '<strong>$1</strong>');
  return text.replace(/\u0000(\d+)\u0000/g, (_, index) => stash[Number(index)]);
}
function cells(line) {
  const result = [];
  let current = '', inCode = false;
  for (let index = 0; index < line.length; index++) {
    const char = line[index];
    if (char === '\\' && line[index + 1] === '|') { current += '|'; index++; continue; }
    if (char === '`') inCode = !inCode;
    if (char === '|' && !inCode) { result.push(current.trim()); current = ''; }
    else current += char;
  }
  result.push(current.trim());
  if (!result[0]) result.shift();
  if (!result.at(-1)) result.pop();
  return result;
}
function markdown(lines, doc) {
  const output = [];
  const isBlock = line => !line.trim() || /^(?:#{1,6} |```|\| |\d+\. |[-*] |---$)/.test(line);
  for (let index = 0; index < lines.length;) {
    const line = lines[index];
    if (!line.trim()) { index++; continue; }
    if (line.startsWith('빠른 찾기:')) { index++; continue; }
    if (line.startsWith('```')) {
      const language = line.slice(3).trim();
      const code = [];
      while (++index < lines.length && !lines[index].startsWith('```')) code.push(lines[index]);
      index++;
      output.push(`<div class="code-block"><div class="code-toolbar"><span>${escape(language || 'TEXT')}</span><button class="copy-code" type="button" aria-label="코드 복사">복사</button></div><pre><code>${escape(code.join('\n'))}</code></pre></div>`);
      continue;
    }
    const heading = line.match(/^(#{1,6}) (.+)$/);
    if (heading) {
      const level = heading[1].length;
      if (level > 1) output.push(`<h${level} id="${doc.id}--${slug(heading[2])}">${inline(heading[2], doc)}</h${level}>`);
      index++; continue;
    }
    if (line.startsWith('|') && lines[index + 1] && /^\|?\s*:?-{3,}/.test(lines[index + 1])) {
      const headers = cells(line);
      index += 2;
      const rows = [];
      while (index < lines.length && lines[index].startsWith('|')) {
        const row = cells(lines[index++]);
        if (row.length !== headers.length) throw new Error(`${doc.file}: table has ${row.length}/${headers.length} cells: ${row.join(' / ')}`);
        const testStatus = doc.id === 'validation' && /^`--/.test(row[0]) && /^[01]$/.test(row[1]);
        rows.push(`<tr>${row.map((cell, cellIndex) => `<td>${testStatus && cellIndex === 1 ? `<span class="result ${cell === '0' ? 'pass' : 'fail'}">${cell === '0' ? '통과 · 0' : '실패 · 1'}</span>` : inline(cell, doc)}</td>`).join('')}</tr>`);
      }
      output.push(`<div class="table-wrap" tabindex="0" role="region" aria-label="${escape(headers.join(' / '))}"><table><thead><tr>${headers.map(header => `<th scope="col">${inline(header, doc)}</th>`).join('')}</tr></thead><tbody>${rows.join('')}</tbody></table></div>`);
      continue;
    }
    const list = line.match(/^(\d+)\. (.*)$|^[-*] (.*)$/);
    if (list) {
      const ordered = Boolean(list[1]);
      const items = [];
      const matcher = ordered ? /^\d+\. (.*)$/ : /^[-*] (.*)$/;
      while (index < lines.length) {
        const item = lines[index].match(matcher);
        if (!item) break;
        items.push(`<li>${inline(item[1], doc)}</li>`);
        index++;
      }
      const tag = ordered ? 'ol' : 'ul';
      output.push(`<${tag}${ordered && list[1] !== '1' ? ` start="${list[1]}"` : ''}>${items.join('')}</${tag}>`);
      continue;
    }
    if (line === '---') { output.push('<hr>'); index++; continue; }
    const paragraph = [line];
    while (++index < lines.length && !isBlock(lines[index])) paragraph.push(lines[index]);
    output.push(`<p>${inline(paragraph.join(' '), doc)}</p>`);
  }
  return output.join('\n');
}
const navigation = [];
const articles = [];
for (const doc of sources) {
  const text = (await readFile(path.join(root, 'Docs', doc.file), 'utf8')).replace(/^\uFEFF/, '').replace(/\r\n/g, '\n');
  const sections = text.split(/(?=^## )/m);
  const headings = [];
  const rendered = sections.map((section, sectionIndex) => {
    const lines = section.trimEnd().split('\n');
    const heading = lines[0]?.match(/^## (.+)$/);
    if (!heading) return `<section class="doc-intro search-block">${markdown(lines, doc)}</section>`;
    const title = heading[1];
    const id = `${doc.id}--${slug(title)}`;
    headings.push({ id, title });
    const collapsible = doc.id === 'prefabs' && /^(Kit:|Common:|Characters:|Level_1F:|Level_B1F:|루트의)/.test(title);
    if (collapsible) {
      const count = title.match(/(\d+)개/);
      return `<details class="content-section search-block prefab-group" id="${id}"${/^(Kit:|Common:)/.test(title) ? ' open' : ''}><summary><span>${inline(title, doc)}</span><span class="summary-meta">${count ? `${count[1]} PREFABS` : 'ART MAP'}<span class="chevron" aria-hidden="true"></span></span></summary><div class="details-body">${markdown(lines.slice(1), doc)}</div></details>`;
    }
    return `<section class="content-section search-block" id="${id}"><h2><span class="section-index">${String(sectionIndex).padStart(2, '0')}</span>${inline(title.replace(/^\d+\. /, ''), doc)}</h2>${markdown(lines.slice(1), doc)}</section>`;
  }).join('\n');
  navigation.push(`<div class="nav-group" data-nav-doc="${doc.id}"><a class="nav-group-title" href="#${doc.id}"><span>${doc.number}</span>${doc.label}</a>${headings.map(heading => `<a class="nav-item" href="#${heading.id}">${escape(heading.title.replace(/^\d+\. /, ''))}</a>`).join('')}</div>`);
  articles.push(`<article class="doc-pane" id="${doc.id}" aria-labelledby="${doc.id}-title"><header class="doc-heading"><div><p class="eyebrow">${doc.number} / ${doc.label}</p><h2 id="${doc.id}-title">${doc.title}</h2><p>${doc.note}</p></div><a class="source-link" href="${doc.file}">Markdown 원문 ↗</a></header>${rendered}</article>`);
}
const template = await readFile(path.join(root, 'Tools/Documentation/ContentHandoffTemplate.html'), 'utf8');
const html = template.replace('<!-- NAVIGATION -->', navigation.join('\n')).replace('<!-- ARTICLES -->', articles.join('\n'));
const ids = [...html.matchAll(/\bid="([^"]+)"/g)].map(match => match[1]);
if (new Set(ids).size !== ids.length) throw new Error('Duplicate HTML IDs');
for (const [, target] of html.matchAll(/href="#([^"]+)"/g)) if (!ids.includes(target)) throw new Error(`Missing anchor: ${target}`);
async function listPrefabs(directory, prefix = '') {
  const files = [];
  for (const entry of await readdir(directory, { withFileTypes: true })) {
    const relative = `${prefix}${entry.name}`;
    if (entry.isDirectory()) files.push(...await listPrefabs(path.join(directory, entry.name), `${relative}/`));
    else if (entry.name.endsWith('.prefab.json')) files.push(relative.slice(0, -'.prefab.json'.length));
  }
  return files;
}
const prefabFiles = await listPrefabs(path.join(root, 'Game/Content/Prefabs'));
for (const file of prefabFiles) if (!html.includes(`<code>${escape(file)}</code>`)) throw new Error(`Missing prefab: ${file}`);
const scripts = [...html.matchAll(/<script>([\s\S]*?)<\/script>/g)];
for (const [, script] of scripts) new Function(script);
const target = path.join(root, 'Docs/ContentProgrammerHandoff.html');
await writeFile(target, html.replace(/\r?\n/g, '\r\n'), 'utf8');
console.log(`Built ${target}\n${prefabFiles.length} prefabs, ${ids.length} anchors, ${Buffer.byteLength(html)} bytes. Inline JavaScript syntax checked.`);
