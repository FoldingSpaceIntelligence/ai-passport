/**
 * Manual update support for the DSH AI Passport panel.
 *
 * This mirrors the Agent Company updater: the update button reads the
 * format-1 DSH plugin index published from this project's GitHub repository.
 * When a newer version is listed, the Host asks DSH's own plugin manager to
 * replace the installed Git commit; the manager keeps rollback and
 * compatibility checks in one place.
 */
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'

// jsDelivr's branch cache can lag for hours; the Contents API reads main immediately.
export const DEFAULT_UPDATE_INDEX_URL = 'https://api.github.com/repos/FoldingSpaceIntelligence/ai-passport/contents/index.json?ref=main'
export const UPDATE_STATUS_SCHEMA = 1
const MAX_INDEX_BYTES = 512 * 1024
const NUMERIC = '(?:0|[1-9]\\d*)'
const NON_NUMERIC = '\\d*[A-Za-z-][0-9A-Za-z-]*'
const PRERELEASE_ID = `(?:${NUMERIC}|${NON_NUMERIC})`
const VERSION = new RegExp(`^(${NUMERIC})\\.(${NUMERIC})\\.(${NUMERIC})(?:-(${PRERELEASE_ID}(?:\\.${PRERELEASE_ID})*))?(?:\\+[0-9A-Za-z-]+(?:\\.[0-9A-Za-z-]+)*)?$`)

export class UpdateError extends Error {
  constructor(message, code = 'update-error') {
    super(message)
    this.name = 'UpdateError'
    this.code = code
  }
}

export function errorMessage(error) {
  return String(error && error.message ? error.message : error).slice(0, 1200)
}

/** Parse an exact SemVer string into comparable parts, or return null. */
export function parseVersion(value) {
  const match = VERSION.exec(String(value || '').trim())
  if (!match) return null
  return {
    major: BigInt(match[1]), minor: BigInt(match[2]), patch: BigInt(match[3]),
    prerelease: match[4] ? match[4].split('.') : [],
  }
}

function comparePrerelease(left, right) {
  if (left.length === 0 || right.length === 0) return left.length === right.length ? 0 : left.length === 0 ? 1 : -1
  for (let i = 0; i < Math.max(left.length, right.length); i += 1) {
    if (left[i] === undefined) return -1
    if (right[i] === undefined) return 1
    const a = left[i], b = right[i]
    const aNumber = /^\d+$/.test(a), bNumber = /^\d+$/.test(b)
    if (aNumber && bNumber) {
      // SemVer numeric identifiers have no leading zeros, so length then
      // lexical order compares arbitrarily large numbers exactly.
      if (a.length !== b.length) return a.length < b.length ? -1 : 1
      if (a !== b) return a < b ? -1 : 1
    } else if (aNumber !== bNumber) {
      return aNumber ? -1 : 1
    } else if (a !== b) {
      return a < b ? -1 : 1
    }
  }
  return 0
}

/** SemVer precedence: -1, 0 or 1. Invalid input throws so a bad manifest is never treated as up to date. */
export function compareVersions(left, right) {
  const a = parseVersion(left), b = parseVersion(right)
  if (!a || !b) throw new UpdateError(`无法比较版本 ${String(left)} 与 ${String(right)}`, 'invalid-version')
  for (const key of ['major', 'minor', 'patch']) {
    if (a[key] !== b[key]) return a[key] < b[key] ? -1 : 1
  }
  return comparePrerelease(a.prerelease, b.prerelease)
}

export function resolveUpdateOptions(config = {}) {
  const rawUrl = typeof config?.updateIndexUrl === 'string' ? config.updateIndexUrl.trim() : ''
  const requestedTimeout = Number(config?.updateTimeoutMs)
  const statusSetting = typeof config?.updateStatusFile === 'string' ? config.updateStatusFile.trim() : ''
  return {
    indexUrl: rawUrl || DEFAULT_UPDATE_INDEX_URL,
    timeoutMs: Number.isFinite(requestedTimeout) ? Math.min(60000, Math.max(1000, requestedTimeout)) : 12000,
    statusFile: statusSetting ? path.resolve(statusSetting) : path.join(os.homedir(), '.dsh', 'ai-passport', 'update-status.json'),
  }
}

/** Build the exact `pnpm add` spec DSH's market reader would use for a Git version entry. */
export function installSpecFor(versionRecord) {
  const source = versionRecord?.source
  if (!source || source.type !== 'git') throw new UpdateError('该版本没有可用的 Git 安装来源', 'unsupported-source')
  if (typeof source.url !== 'string' || !/^https:\/\//i.test(source.url)) throw new UpdateError('Git 来源必须是 HTTPS 仓库地址', 'invalid-source')
  if (!/^[0-9a-fA-F]{40}$/.test(String(source.commit || ''))) throw new UpdateError('Git 来源必须固定到完整提交', 'invalid-source')
  const repository = source.url.endsWith('.git') ? source.url : `${source.url}.git`
  const directory = typeof source.path === 'string' && source.path ? `&path:/${source.path.replace(/^\/+|\/+$/g, '')}` : ''
  return `git+${repository}#${source.commit}${directory}`
}

/** Find the newest listed version of one plugin and compare it with the installed version. */
export function selectUpdateTarget(index, name, currentVersion) {
  if (!index || typeof index !== 'object' || index.format !== 1 || !Array.isArray(index.plugins)) {
    throw new UpdateError('更新索引不是 DSH format-1 索引', 'invalid-index')
  }
  const plugin = index.plugins.find(entry => entry && entry.name === name)
  if (!plugin) throw new UpdateError('更新索引里没有本插件', 'plugin-missing')
  const versions = Array.isArray(plugin.versions) ? plugin.versions : []
  if (versions.length === 0) throw new UpdateError('更新索引没有列出本插件的版本', 'versions-missing')
  for (const entry of versions) {
    if (!entry || !parseVersion(entry.version)) {
      throw new UpdateError(`更新索引包含无效版本号：${String(entry?.version)}`, 'invalid-index')
    }
  }
  const target = [...versions].sort((left, right) => compareVersions(right.version, left.version))[0]
  return { target, latestVersion: target.version, hasUpdate: compareVersions(target.version, currentVersion) > 0 }
}

export async function fetchUpdateIndex(indexUrl, { fetchImpl = globalThis.fetch, timeoutMs = 12000 } = {}) {
  let url
  try { url = new URL(indexUrl) } catch { throw new UpdateError('更新索引地址无效', 'invalid-index-url') }
  if (url.protocol !== 'https:' && url.protocol !== 'http:') throw new UpdateError('更新索引地址必须使用 HTTP(S)', 'invalid-index-url')
  if (typeof fetchImpl !== 'function') throw new UpdateError('当前 DSH 运行环境没有可用的 fetch', 'no-fetch')
  const controller = new AbortController()
  const timer = setTimeout(() => controller.abort(), timeoutMs)
  timer.unref?.()
  try {
    const response = await fetchImpl(url.href, {
      method: 'GET',
      headers: {
        accept: 'application/json',
        'cache-control': 'no-cache',
        'user-agent': 'dsh-context-hub-updater',
      },
      signal: controller.signal,
    })
    if (!response || !response.ok) throw new UpdateError(`读取更新索引失败（HTTP ${response?.status ?? '?'}）`, 'index-http')
    const declaredLength = Number(response.headers?.get?.('content-length'))
    if (Number.isFinite(declaredLength) && declaredLength > MAX_INDEX_BYTES) throw new UpdateError('更新索引文件过大', 'index-too-large')
    const text = await response.text()
    if (Buffer.byteLength(text, 'utf8') > MAX_INDEX_BYTES) throw new UpdateError('更新索引文件过大', 'index-too-large')
    let parsed
    try { parsed = JSON.parse(text) } catch { throw new UpdateError('更新索引不是有效的 JSON', 'invalid-index') }
    // GitHub's contents API wraps a file as base64 JSON. Accept that wrapper as
    // well as a direct format-1 index, so the default URL stays fresh.
    if (parsed && typeof parsed === 'object' && parsed.encoding === 'base64' && typeof parsed.content === 'string') {
      try {
        parsed = JSON.parse(Buffer.from(parsed.content.replace(/\s+/g, ''), 'base64').toString('utf8'))
      } catch { throw new UpdateError('GitHub 返回的更新索引无法解码', 'invalid-index') }
    }
    return parsed
  } catch (error) {
    if (error instanceof UpdateError) throw error
    if (error?.name === 'AbortError') throw new UpdateError('读取更新索引超时，请检查网络后重试', 'index-timeout')
    throw new UpdateError(`读取更新索引失败：${errorMessage(error)}`, 'index-network')
  } finally {
    clearTimeout(timer)
  }
}

/** Read last update's persisted outcome. Files are private to the current OS user. */
export function readUpdateStatus(file) {
  try {
    const value = JSON.parse(fs.readFileSync(file, 'utf8'))
    if (!value || value.schema !== UPDATE_STATUS_SCHEMA) return null
    return value
  } catch { return null }
}

export function writeUpdateStatus(file, value) {
  try {
    fs.mkdirSync(path.dirname(file), { recursive: true, mode: 0o700 })
    const temp = `${file}.${process.pid}.${Date.now()}.tmp`
    fs.writeFileSync(temp, `${JSON.stringify({ schema: UPDATE_STATUS_SCHEMA, ...value }, null, 2)}\n`, { mode: 0o600, flag: 'wx' })
    fs.renameSync(temp, file)
  } catch { /* update status is diagnostic only; never make an update fail because of it */ }
}

/**
 * Ask DSH's plugin manager whether this installation can use the built-in
 * updater, then return a small, serializable description for the button.
 */
export async function checkForUpdate({ name, currentVersion, options, manager, fetchImpl }) {
  const index = await fetchUpdateIndex(options.indexUrl, { fetchImpl, timeoutMs: options.timeoutMs })
  let bundle = null
  let managerError = ''
  if (!manager || typeof manager.listBundles !== 'function' || typeof manager.updateBundle !== 'function') {
    managerError = 'pluginManager 不可用'
  } else {
    try {
      const list = await manager.listBundles({ names: [name] })
      bundle = Array.isArray(list) ? list.find(entry => entry && entry.name === name) || null : null
    } catch (error) { managerError = errorMessage(error) }
  }
  // The profile's installed version is authoritative. After a restart-required
  // update this differs from the old manifest still loaded in the process.
  const installedVersion = typeof bundle?.version === 'string' && parseVersion(bundle.version) ? bundle.version : currentVersion
  const selected = selectUpdateTarget(index, name, installedVersion)
  const target = selected.target
  const installKind = bundle?.update || null
  let canUpdate = false
  let reasonCode = 'up-to-date'
  let spec = ''
  if (selected.hasUpdate) {
    if (managerError) reasonCode = 'manager-unavailable'
    else if (!bundle) reasonCode = 'not-installed'
    else if (installKind !== 'git') reasonCode = installKind === 'registry' ? 'registry' : 'not-git'
    else if (target.source?.type !== 'git') reasonCode = 'unsupported-source'
    else {
      try { spec = installSpecFor(target); canUpdate = true; reasonCode = 'ready' }
      catch (error) { managerError = errorMessage(error); reasonCode = 'unsupported-source' }
    }
  }
  return {
    ok: true,
    name,
    current: installedVersion,
    runningVersion: currentVersion,
    latest: selected.latestVersion,
    hasUpdate: selected.hasUpdate,
    canUpdate,
    reasonCode,
    spec,
    source: target.source && typeof target.source === 'object'
      ? { type: target.source.type, commit: target.source.commit || null }
      : null,
    engines: target.engines && typeof target.engines === 'object' ? target.engines : {},
    installKind,
    detail: managerError || undefined,
    checkedAt: new Date().toISOString(),
    lastUpdate: readUpdateStatus(options.statusFile),
  }
}

/** Summarize a DSH PluginUpdateResult for the UI and persisted status. */
export function summarizeUpdateResult(result) {
  const application = result?.result?.application || 'failed'
  const succeeded = (application === 'applied' || application === 'restart-required') && result?.result?.changed !== false
  const diagnostic = result?.result?.error?.diagnostic || result?.result?.error?.code
    || result?.restore?.error?.diagnostic || result?.restore?.error?.code || ''
  let message = diagnostic
  if (!succeeded && !message) message = `更新没有完成（${result?.step || 'unknown'} / ${application}）`
  return {
    ok: succeeded,
    restartRequired: application === 'restart-required',
    from: result?.from || '',
    to: result?.to || '',
    step: result?.step || 'check',
    application,
    restored: result?.restore ? result.restore.application : undefined,
    message: String(message).slice(0, 1200),
  }
}
