import test from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import {
  checkForUpdate, compareVersions, fetchUpdateIndex, installSpecFor, parseVersion, readUpdateStatus,
  resolveUpdateOptions, selectUpdateTarget, summarizeUpdateResult, writeUpdateStatus,
} from './updater.js'

const NAME = '@foldingspaceintelligence/dsh-ai-passport'
const COMMIT = 'a'.repeat(40)
const NEXT = {
  version: '1.6.0', publishTimestamp: 1790000000,
  source: { type: 'git', url: 'https://github.com/FoldingSpaceIntelligence/ai-passport', commit: COMMIT },
  engines: { dsh: '^0.3.0-rc.1' },
}
const INDEX = { format: 1, title: 'Context Hub', plugins: [{ name: NAME, versions: [NEXT] }] }
const reply = body => ({ ok: true, status: 200, text: async () => (typeof body === 'string' ? body : JSON.stringify(body)) })
const options = (dir, extra = {}) => ({ indexUrl: 'https://example.test/index.json', timeoutMs: 2000, statusFile: path.join(dir, 'update-status.json'), ...extra })

test('version comparison follows SemVer precedence and rejects malformed versions', () => {
  assert.equal(compareVersions('1.5.0', '1.4.9'), 1)
  assert.equal(compareVersions('1.5.0', '1.5.0'), 0)
  assert.equal(compareVersions('1.5.0', '1.5.0-rc.1'), 1)
  assert.equal(compareVersions('1.5.0-beta.2', '1.5.0-beta.10'), -1)
  assert.equal(compareVersions('1.5.0-1', '1.5.0-alpha'), -1)
  assert.throws(() => compareVersions('1.5', '1.5.0'), /无法比较版本/)
  for (const bad of ['01.5.0', '1.5.0-01', '1.5.0-alpha..1', 'v1.5.0', '1.5.0-']) {
    assert.equal(parseVersion(bad), null, bad)
  }
})

test('the newest listed version is chosen regardless of index order', () => {
  const index = { format: 1, plugins: [{ name: NAME, versions: [
    { ...NEXT, version: '1.5.0', source: { ...NEXT.source, commit: 'b'.repeat(40) } },
    NEXT,
    { ...NEXT, version: '1.5.1', source: { ...NEXT.source, commit: 'c'.repeat(40) } },
  ] }] }
  const selected = selectUpdateTarget(index, NAME, '1.5.0')
  assert.equal(selected.latestVersion, '1.6.0')
  assert.equal(selected.hasUpdate, true)
  assert.equal(selected.target.source.commit, COMMIT)
  assert.equal(selectUpdateTarget(index, NAME, '1.6.0').hasUpdate, false)
  assert.equal(selectUpdateTarget(index, NAME, '1.7.0').hasUpdate, false)
  assert.throws(() => selectUpdateTarget({ format: 2 }, NAME, '1.5.0'), /format-1/)
  assert.throws(() => selectUpdateTarget({ format: 1, plugins: [] }, NAME, '1.5.0'), /没有本插件/)
  const malformed = { format: 1, plugins: [{ name: NAME, versions: [{ ...NEXT, version: '01.6.0' }] }] }
  assert.throws(() => selectUpdateTarget(malformed, NAME, '1.5.0'), /无效版本号/)
})

test('install specs are pinned to the full commit and mirror the DSH market format', () => {
  assert.equal(installSpecFor(NEXT), `git+https://github.com/FoldingSpaceIntelligence/ai-passport.git#${COMMIT}`)
  assert.equal(
    installSpecFor({ ...NEXT, source: { ...NEXT.source, url: 'https://github.com/example/monorepo.git', path: 'packages/context-hub' } }),
    `git+https://github.com/example/monorepo.git#${COMMIT}&path:/packages/context-hub`,
  )
  assert.throws(() => installSpecFor({ source: { type: 'npm' } }), /Git 安装来源/)
  assert.throws(() => installSpecFor({ source: { ...NEXT.source, commit: 'main' } }), /完整提交/)
  assert.throws(() => installSpecFor({ source: { ...NEXT.source, url: 'http://github.com/example/repo' } }), /HTTPS/)
})

test('index fetch reports HTTP, JSON, size and network failures without throwing raw documents', async () => {
  const fetched = await fetchUpdateIndex('https://example.test/index.json', { fetchImpl: async () => reply(INDEX) })
  assert.equal(fetched.plugins[0].name, NAME)
  await assert.rejects(fetchUpdateIndex('https://example.test/index.json', { fetchImpl: async () => ({ ok: false, status: 503 }) }), /HTTP 503/)
  await assert.rejects(fetchUpdateIndex('https://example.test/index.json', { fetchImpl: async () => reply('not json') }), /有效的 JSON/)
  await assert.rejects(fetchUpdateIndex('https://example.test/index.json', { fetchImpl: async () => { throw new Error('offline') } }), /offline/)
  await assert.rejects(fetchUpdateIndex('not a url', { fetchImpl: async () => reply(INDEX) }), /地址无效/)
  const oversized = { ok: true, status: 200, headers: { get: () => String(600 * 1024) }, text: async () => '' }
  await assert.rejects(fetchUpdateIndex('https://example.test/index.json', { fetchImpl: async () => oversized }), /文件过大/)
})

test('index fetch also accepts a GitHub contents API base64 wrapper', async () => {
  const wrapped = {
    name: 'index.json', type: 'file', encoding: 'base64',
    content: Buffer.from(JSON.stringify(INDEX), 'utf8').toString('base64').replace(/(.{60})/g, '$1\n'),
  }
  const result = await fetchUpdateIndex('https://api.github.com/repos/example/repo/contents/index.json?ref=main', {
    fetchImpl: async () => reply(wrapped),
  })
  assert.equal(result.format, 1)
  assert.equal(result.plugins[0].name, NAME)
  await assert.rejects(fetchUpdateIndex('https://api.github.com/contents/index.json', { fetchImpl: async () => reply({ encoding: 'base64', content: 'bm90IGpzb24=' }) }), /无法解码/)
})

test('checkForUpdate reports an available Git update and the exact DSH install spec', async () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'ai-passport-updater-'))
  try {
    let listed = null
    const manager = {
      listBundles: async ({ names }) => { listed = names; return [{ name: NAME, version: '1.5.0', update: 'git' }] },
      updateBundle: async () => { throw new Error('not called by check') },
    }
    const result = await checkForUpdate({
      name: NAME, currentVersion: '1.5.0', options: options(dir), manager, fetchImpl: async () => reply(INDEX),
    })
    assert.deepEqual(listed, [NAME])
    assert.equal(result.ok, true)
    assert.equal(result.hasUpdate, true)
    assert.equal(result.canUpdate, true)
    assert.equal(result.reasonCode, 'ready')
    assert.equal(result.latest, '1.6.0')
    assert.equal(result.spec, installSpecFor(NEXT))
    assert.equal(result.lastUpdate, null)
    assert.equal(result.current, '1.5.0')
    assert.equal(result.runningVersion, '1.5.0')

    writeUpdateStatus(path.join(dir, 'update-status.json'), { phase: 'updated', from: '1.3.0', to: '1.5.0' })
    const persisted = readUpdateStatus(path.join(dir, 'update-status.json'))
    assert.equal(persisted.phase, 'updated')
    assert.equal(persisted.to, '1.5.0')
  } finally { fs.rmSync(dir, { recursive: true, force: true }) }
})

test('the profile installed version is authoritative after a restart-required update', async () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'ai-passport-updater-'))
  try {
    // The old process still runs the 1.5.0 manifest while the profile already
    // has 1.6.0 installed and waiting for a restart.
    const manager = { listBundles: async () => [{ name: NAME, version: '1.6.0', update: 'git' }], updateBundle: async () => ({}) }
    const result = await checkForUpdate({
      name: NAME, currentVersion: '1.5.0', options: options(dir), manager, fetchImpl: async () => reply(INDEX),
    })
    assert.equal(result.current, '1.6.0')
    assert.equal(result.runningVersion, '1.5.0')
    assert.equal(result.latest, '1.6.0')
    assert.equal(result.hasUpdate, false)
    assert.equal(result.reasonCode, 'up-to-date')
  } finally { fs.rmSync(dir, { recursive: true, force: true }) }
})

test('checkForUpdate explains when this installation cannot use the in-plugin updater', async () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'ai-passport-updater-'))
  try {
    const run = manager => checkForUpdate({
      name: NAME, currentVersion: '1.5.0', options: options(dir), manager, fetchImpl: async () => reply(INDEX),
    })
    const registry = await run({ listBundles: async () => [{ name: NAME, update: 'registry' }], updateBundle: async () => ({}) })
    assert.equal(registry.canUpdate, false)
    assert.equal(registry.reasonCode, 'registry')
    const linked = await run({ listBundles: async () => [{ name: NAME }], updateBundle: async () => ({}) })
    assert.equal(linked.canUpdate, false)
    assert.equal(linked.reasonCode, 'not-git')
    const missing = await run({ listBundles: async () => [], updateBundle: async () => ({}) })
    assert.equal(missing.reasonCode, 'not-installed')
    const unavailable = await run(undefined)
    assert.equal(unavailable.reasonCode, 'manager-unavailable')
    const thrown = await run({ listBundles: async () => { throw new Error('profile unreadable') }, updateBundle: async () => ({}) })
    assert.equal(thrown.reasonCode, 'manager-unavailable')
    assert.match(thrown.detail, /profile unreadable/)
  } finally { fs.rmSync(dir, { recursive: true, force: true }) }
})

test('checkForUpdate reflects up-to-date installs and index failures', async () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'ai-passport-updater-'))
  try {
    const manager = { listBundles: async () => [{ name: NAME, update: 'git' }], updateBundle: async () => ({}) }
    const latest = await checkForUpdate({
      name: NAME, currentVersion: '1.6.0', options: options(dir), manager, fetchImpl: async () => reply(INDEX),
    })
    assert.equal(latest.hasUpdate, false)
    assert.equal(latest.canUpdate, false)
    assert.equal(latest.reasonCode, 'up-to-date')
    await assert.rejects(
      checkForUpdate({ name: NAME, currentVersion: '1.6.0', options: options(dir), manager, fetchImpl: async () => reply('<html>') }),
      /有效的 JSON/,
    )
  } finally { fs.rmSync(dir, { recursive: true, force: true }) }
})

test('update results distinguish success, restart-required and failure with diagnostics', () => {
  const base = { from: '1.5.0', to: '1.6.0', step: 'install' }
  const success = summarizeUpdateResult({ ...base, result: { changed: true, application: 'applied', stage: 'install', target: NAME } })
  assert.equal(success.ok, true)
  assert.equal(success.restartRequired, false)
  const restart = summarizeUpdateResult({ ...base, result: { changed: true, application: 'restart-required', stage: 'install', target: NAME } })
  assert.equal(restart.ok, true)
  assert.equal(restart.restartRequired, true)
  const failed = summarizeUpdateResult({ ...base, step: 'remove', result: { changed: false, application: 'failed', stage: 'remove', target: NAME, error: { code: 'operation-error', diagnostic: 'pnpm failed' } } })
  assert.equal(failed.ok, false)
  assert.equal(failed.message, 'pnpm failed')
  assert.equal(failed.step, 'remove')
  const restored = summarizeUpdateResult({ ...base, result: { changed: false, application: 'failed', stage: 'install', target: NAME }, restore: { changed: true, application: 'applied', stage: 'install', target: NAME } })
  assert.equal(restored.ok, false)
  assert.equal(restored.restored, 'applied')
  assert.match(restored.message, /更新没有完成/)
})

test('update options default to the published index and stay inside their bounds', () => {
  const defaults = resolveUpdateOptions({})
  assert.equal(defaults.indexUrl, 'https://api.github.com/repos/FoldingSpaceIntelligence/ai-passport/contents/index.json?ref=main')
  assert.equal(defaults.timeoutMs, 12000)
  const custom = resolveUpdateOptions({ updateIndexUrl: 'https://example.test/index.json', updateTimeoutMs: 999999, updateStatusFile: '/tmp/custom-update-status.json' })
  assert.equal(custom.indexUrl, 'https://example.test/index.json')
  assert.equal(custom.timeoutMs, 60000)
  assert.equal(custom.statusFile, '/tmp/custom-update-status.json')
})
