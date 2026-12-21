/**
 * Per-owner badge profile and personalized-firmware builds.
 *
 * The Nil Passport firmware currently bakes the owner's avatar, name and title
 * into the application image. This module saves those choices in the DSH home
 * directory, turns them into a reproducible member pack, builds a fresh merged
 * image in an isolated staging directory, and exposes a narrow flash action.
 *
 * Nothing here is a Context Hub credential: the device bearer remains in
 * passport.js's private state file. Build logs are summarized rather than
 * streamed back to the browser, and the source checkout is never edited.
 */
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import crypto from 'node:crypto'
import { fileURLToPath } from 'node:url'
import { spawn } from 'node:child_process'
import { discoverSerialPorts, passportHome } from './passport.js'

const PROFILE_VERSION = 1
export const AVATAR_SIDE = 64
export const AVATAR_CELL_COUNT = AVATAR_SIDE * AVATAR_SIDE
export const PROFILE_LIMITS = Object.freeze({ name: 16, title: 28 })
const MEMBER_ID_RE = /^[a-z0-9][a-z0-9_-]{0,31}$/
const AVATAR_BASE64_RE = /^[A-Za-z0-9+/]+={0,2}$/
const SOURCE_FILES = ['CMakeLists.txt', 'partitions.csv', 'sdkconfig.defaults', 'dependencies.lock']
const SOURCE_DIRS = ['components', 'main', 'tools']
const BUILD_OUTPUT = path.join('build', 'FoloToy-AI-Passport-full.bin')
const BUILD_META = 'last-build.json'

function iso(now) {
  try { return new Date(now()).toISOString() } catch { return new Date().toISOString() }
}

export function personalizationFile(config = {}) {
  if (typeof config.profileFile === 'string' && config.profileFile.trim()) return path.resolve(config.profileFile)
  return path.join(passportHome(config), 'profile.json')
}

export function firmwareBuildRoot(config = {}) {
  if (typeof config.buildRoot === 'string' && config.buildRoot.trim()) return path.resolve(config.buildRoot)
  return path.join(passportHome(config), 'firmware-build')
}

function firmwareRoot(config = {}) {
  if (typeof config.firmwareRoot === 'string' && config.firmwareRoot.trim()) return path.resolve(config.firmwareRoot)
  return path.dirname(fileURLToPath(import.meta.url))
}

function expandHome(raw) {
  const value = String(raw || '').trim()
  if (!value) return ''
  if (value === '~') return os.homedir()
  return value.startsWith('~/') ? path.join(os.homedir(), value.slice(2)) : value
}

function defaultIdfExport() {
  return path.join(os.homedir(), 'esp', 'esp-idf-v5.5.3', 'export.sh')
}

function codePointLength(text) {
  return Array.from(text).length
}

/** Refuse characters that no bundled bitmap font can render and that make a badge label unsafe. */
export function allowedProfileText(text) {
  for (const char of Array.from(String(text || ''))) {
    const cp = char.codePointAt(0)
    if (cp === 9) continue
    if (cp >= 0x20 && cp <= 0x7e) continue
    if (cp >= 0x3000 && cp <= 0x303f) continue
    if (cp >= 0x4e00 && cp <= 0x9fff) continue
    if (cp >= 0xff00 && cp <= 0xffef) continue
    if ([0x00b7, 0x2013, 0x2014, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2026].includes(cp)) continue
    return false
  }
  return true
}

export function validateProfileText(raw, label, maximum) {
  if (typeof raw !== 'string') throw new Error(`${label}必须是文字`)
  if (/[\u0000-\u001f\u007f]/.test(raw)) throw new Error(`${label}不能包含换行或控制字符`)
  const text = raw.normalize('NFC').replace(/\s+/g, ' ').trim()
  if (!text) throw new Error(`请填写${label}`)
  if (!allowedProfileText(text)) throw new Error(`${label}含有暂不支持显示的字符；请改用中文、拉丁字母、数字和常用标点`)
  if (codePointLength(text) > maximum) throw new Error(`${label}不能超过 ${maximum} 个字`)
  return text
}

export function slugifyMemberId(name) {
  const ascii = String(name || '').normalize('NFKD').replace(/[^\x00-\x7f]/g, '')
    .toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/^-+|-+$/g, '')
  if (ascii) return ascii.slice(0, 24)
  const digest = crypto.createHash('sha256').update(String(name || 'member')).digest('hex').slice(0, 8)
  return `member-${digest}`
}

function normalizeMemberId(raw) {
  const id = String(raw || '').trim().toLowerCase()
  if (!MEMBER_ID_RE.test(id)) {
    throw new Error('成员标识只能是小写字母、数字、短横线或下划线，最长 32 个字符')
  }
  return id
}

function decodeCString(body) {
  try { return JSON.parse(`"${body}"`) } catch { return String(body || '') }
}

function readMemberDefaults(root) {
  let text = ''
  try { text = fs.readFileSync(path.join(root, 'main', 'nil_member.h'), 'utf8') } catch { /* fall through */ }
  const pick = name => {
    const match = text.match(new RegExp(`^#define\\s+${name}\\s+"((?:\\\\.|[^"])*)"`, 'm'))
    return match ? decodeCString(match[1]) : ''
  }
  return {
    id: pick('NIL_MEMBER_ID') || 'member',
    name: pick('NIL_MEMBER_NAME') || 'Your name',
    title: pick('NIL_MEMBER_TITLE') || 'Your role',
  }
}

function writePrivateJson(file, value) {
  fs.mkdirSync(path.dirname(file), { recursive: true, mode: 0o700 })
  try { fs.chmodSync(path.dirname(file), 0o700) } catch { /* best effort */ }
  const temp = `${file}.${process.pid}.${Date.now()}.tmp`
  fs.writeFileSync(temp, JSON.stringify(value, null, 2) + '\n', { mode: 0o600 })
  try { fs.chmodSync(temp, 0o600) } catch { /* best effort */ }
  fs.renameSync(temp, file)
}

function readJson(file) {
  try { return JSON.parse(fs.readFileSync(file, 'utf8')) } catch { return null }
}

function emptyBuild() {
  return { phase: 'idle', message: '', startedAt: null, finishedAt: null, artifact: null, size: null, sha256: null, profileId: null, fingerprint: null }
}

function waitForChild(child, args, options) {
  return new Promise(resolve => {
    let stdout = ''
    let stderr = ''
    const limit = options.maxOutput || 64 * 1024
    const append = (text, chunk) => (text + chunk.toString()).slice(-limit)
    let timedOut = false
    const timer = setTimeout(() => {
      timedOut = true
      try { child.kill('SIGTERM') } catch { /* best effort */ }
    }, options.timeoutMs || 120000)
    timer.unref?.()
    child.stdout?.on('data', chunk => { stdout = append(stdout, chunk) })
    child.stderr?.on('data', chunk => { stderr = append(stderr, chunk) })
    child.once('error', error => {
      clearTimeout(timer)
      resolve({ code: -1, stdout, stderr: `${stderr}\n${error.message}`.trim(), signal: null, timedOut })
    })
    child.once('close', (code, signal) => {
      clearTimeout(timer)
      resolve({ code: code ?? -1, stdout, stderr, signal, timedOut })
    })
  })
}

function runProcess(command, args, options = {}) {
  const child = spawn(command, args, {
    cwd: options.cwd,
    env: options.env || process.env,
    stdio: ['ignore', 'pipe', 'pipe'],
  })
  options.onChild?.(child)
  return waitForChild(child, args, options)
}

function failureText(result) {
  if (!result) return '没有收到构建结果'
  if (result.timedOut) return '操作超时'
  const tail = String(result.stderr || result.stdout || '').trim().split(/\r?\n/).slice(-5).join('\n').slice(-700)
  return tail || `退出码 ${result.code ?? '?'}`
}

function decodeAvatarCells(value) {
  if (value === null) return null
  if (typeof value !== 'string') throw new Error('头像数据必须是 base64 字符串')
  const compact = value.replace(/\s+/g, '')
  if (!compact || compact.length > 8192 || !AVATAR_BASE64_RE.test(compact)) throw new Error('头像数据格式不正确')
  const bytes = Buffer.from(compact, 'base64')
  if (bytes.length !== AVATAR_CELL_COUNT) throw new Error('头像必须是 64 × 64 像素')
  if (bytes.some(byte => byte > 3)) throw new Error('头像数据包含未知的颜色级别')
  return bytes
}

function rgb565(r, g, b) {
  return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
}

const NEON = [0x39, 0xff, 0x14]
const AVATAR_LEVELS = [0.0, 0.33, 0.62, 1.0]
const AVATAR_PALETTE = AVATAR_LEVELS.map(level => rgb565(...NEON.map(channel => Math.round(channel * level))))

/**
 * Build a valid NAV1 clip file for a static 64 × 64 avatar. All four clips and
 * all 32 frames share the rest pose, so the button animation steps remain
 * harmless no-ops while the uploaded pixel portrait stays on the card.
 */
export function staticAvatarClips(cells) {
  if (!(cells instanceof Uint8Array) || cells.length !== AVATAR_CELL_COUNT) throw new Error('avatar cells must be 64 × 64')
  if (cells.some(cell => cell > 3)) throw new Error('avatar cells must be 0..3')
  const width = AVATAR_SIDE * 3
  const height = width
  const clips = 4
  const frames = 32
  const tile = 4
  const scale = 3
  const rest = Buffer.alloc(AVATAR_CELL_COUNT * 2)
  for (let i = 0; i < cells.length; i++) rest.writeUInt16LE(AVATAR_PALETTE[cells[i]], i * 2)
  const header = Buffer.alloc(16)
  header.write('NAV1', 0, 'ascii')
  header.writeUInt16LE(width, 4)
  header.writeUInt16LE(height, 6)
  header.writeUInt16LE(tile, 8)
  header.writeUInt16LE(clips, 10)
  header.writeUInt16LE(frames, 12)
  header.writeUInt16LE(scale, 14)
  const offsets = Buffer.alloc(clips * frames * 4)
  let cursor = 16 + rest.length + offsets.length
  for (let clip = 0; clip < clips; clip++) {
    offsets.writeUInt32LE(0, (clip * frames) * 4)
    for (let frame = 1; frame < frames; frame++) {
      offsets.writeUInt32LE(cursor, (clip * frames + frame) * 4)
      cursor += 2
    }
  }
  const records = Buffer.alloc(cursor - (16 + rest.length + offsets.length))
  return Buffer.concat([header, rest, offsets, records])
}

function profileFingerprint(profile) {
  return crypto.createHash('sha256').update(JSON.stringify({
    id: profile.id, name: profile.name, title: profile.title, avatarCells: profile.avatarCells || null,
  })).digest('hex').slice(0, 16)
}

function buildHubConfig(hub) {
  if (hub === null || hub === undefined) return null
  if (typeof hub !== 'object' || typeof hub.endpoint !== 'string' || typeof hub.deviceToken !== 'string')
    throw new Error('Context Hub 绑定资料不完整，无法写入 Agent 收件箱配置')
  let url
  try { url = new URL(hub.endpoint) } catch { throw new Error('Context Hub 地址无效') }
  const loopback = ['127.0.0.1', 'localhost', '[::1]', '::1'].includes(url.hostname)
  if (!(url.protocol === 'https:' || (url.protocol === 'http:' && loopback)))
    throw new Error('Context Hub 必须使用 HTTPS（本机开发地址可用 HTTP）')
  if (!/^[A-Za-z0-9_.:-]{8,512}$/.test(hub.deviceToken))
    throw new Error('Context Hub 电子工牌令牌格式不正确')
  return { endpoint: url.origin, deviceToken: hub.deviceToken }
}

function cString(value) {
  return String(value).replace(/\\/g, '\\\\').replace(/"/g, '\\"')
}

function writeHubSecrets(repo, hub) {
  const header = [
    '// Generated in the isolated build copy by the DSH AI Passport plugin.',
    '// Never copy this file back to the source checkout or commit it.',
    '#pragma once',
    `#define NIL_HUB_URL "${cString(hub.endpoint)}"`,
    `#define NIL_HUB_DEVICE_TOKEN "${cString(hub.deviceToken)}"`,
    '',
  ].join('\n')
  const target = path.join(repo, 'main', 'nil_secrets.h')
  fs.writeFileSync(target, header, { mode: 0o600 })
  try { fs.chmodSync(target, 0o600) } catch { /* best effort */ }
}

function publicProfile(profile) {
  return {
    id: profile.id,
    name: profile.name,
    title: profile.title,
    avatarCells: profile.avatarCells || null,
    updatedAt: profile.updatedAt || null,
  }
}

function artifactExists(file) {
  try { return typeof file === 'string' && fs.statSync(file).isFile() && fs.statSync(file).size > 0 } catch { return false }
}

/**
 * @param {object} options
 * @param {object} [options.config] DSH plugin config (profileFile, buildRoot, firmwareRoot, idfExport, python)
 * @param {Function} [options.run] injectable process runner for tests
 * @param {Function} [options.serialReader] injectable USB port lister
 */
export function createPersonalization({
  config = {},
  now = () => Date.now(),
  run = runProcess,
  serialReader = discoverSerialPorts,
} = {}) {
  const storeFile = personalizationFile(config)
  const buildRoot = firmwareBuildRoot(config)
  const sourceRoot = firmwareRoot(config)
  const stageRoot = buildRoot
  const buildMetaFile = path.join(buildRoot, BUILD_META)
  const python = String(config.python || process.env.AI_PASSPORT_PYTHON || 'python3')
  let build = null
  let flash = { phase: 'idle', message: '', port: null, startedAt: null, finishedAt: null }
  let buildPromise = null
  let flashPromise = null
  let activeChild = null
  let disposed = false

  function readState() {
    const value = readJson(storeFile)
    if (value && value.version === PROFILE_VERSION && value.profile && typeof value.profile === 'object') return value
    return null
  }

  function savedProfile() {
    const state = readState()
    const defaults = readMemberDefaults(sourceRoot)
    const stored = state?.profile || defaults
    return {
      id: stored.id || defaults.id,
      name: stored.name || defaults.name,
      title: stored.title || defaults.title,
      avatarCells: typeof stored.avatarCells === 'string' ? stored.avatarCells : null,
      updatedAt: stored.updatedAt || null,
      fingerprint: stored.fingerprint || null,
    }
  }

  function storedSettings() {
    return readState()?.settings || {}
  }

  function idfExportSelection() {
    const settings = storedSettings()
    const explicit = [
      ['profile', expandHome(settings.idfExport)],
      ['config', expandHome(config.idfExport)],
      ['environment', expandHome(process.env.AI_PASSPORT_IDF_EXPORT)],
    ].find(([, candidate]) => candidate)
    if (explicit) {
      return { path: explicit[1], source: explicit[0], configured: Boolean(fs.existsSync(explicit[1])) }
    }
    // A fresh install usually has no explicit path. Look for the standard
    // Espressif locations and any export.sh one directory below ~/esp, then
    // fall through to the documented default. The selected path is only a
    // read-only lookup; nothing is installed or modified by this probe.
    const detected = []
    if (process.env.IDF_PATH) detected.push(['idf-path', path.join(expandHome(process.env.IDF_PATH), 'export.sh')])
    try {
      for (const entry of fs.readdirSync(path.join(os.homedir(), 'esp'), { withFileTypes: true })) {
        if (entry.isDirectory()) detected.push(['detected', path.join(os.homedir(), 'esp', entry.name, 'export.sh')])
      }
    } catch { /* no ~/esp directory */ }
    detected.push(['default', defaultIdfExport()])
    const selected = detected.find(([, candidate]) => fs.existsSync(candidate)) || detected[detected.length - 1]
    return { path: selected[1], source: selected[0], configured: fs.existsSync(selected[1]) }
  }

  function firmwareAvailable() {
    return ['main/nil_member.h', 'main/fonts/nil_font_36.c', 'tools/nil_apply_member.py', 'tools/validate.sh']
      .every(file => fs.existsSync(path.join(sourceRoot, file)))
  }

  function readPersistedBuild() {
    const value = readJson(buildMetaFile)
    if (!value || value.phase !== 'ready' || !artifactExists(value.artifact)) return null
    return { ...emptyBuild(), ...value }
  }

  function currentBuild() {
    if (build) {
      if (build.phase === 'ready' || build.phase === 'failed' || build.phase === 'staging' || build.phase === 'building') {
        return { ...build, stale: build.phase === 'ready' && build.fingerprint !== profileFingerprint(savedProfile()) }
      }
    }
    const persisted = readPersistedBuild()
    if (persisted) {
      return { ...persisted, stale: persisted.fingerprint !== profileFingerprint(savedProfile()) }
    }
    return emptyBuild()
  }

  function status() {
    const profile = savedProfile()
    const idf = idfExportSelection()
    const b = currentBuild()
    return {
      profile: { ...publicProfile(profile), saved: Boolean(readState()) },
      fingerprint: profileFingerprint(profile),
      build: b,
      flash: { ...flash },
      settings: {
        idfExport: storedSettings().idfExport || config.idfExport || process.env.AI_PASSPORT_IDF_EXPORT || '',
      },
      capabilities: {
        firmwareSource: firmwareAvailable(),
        idfExport: { configured: idf.configured, source: idf.source, path: idf.path },
        python,
      },
      limits: { ...PROFILE_LIMITS, avatarSide: AVATAR_SIDE },
    }
  }

  function saveProfile(input = {}) {
    if (!input || typeof input !== 'object' || Array.isArray(input)) throw new Error('资料格式不正确')
    const previous = savedProfile()
    const name = validateProfileText(input.name, '显示名', PROFILE_LIMITS.name)
    const title = validateProfileText(input.title, '岗位 / 介绍', PROFILE_LIMITS.title)
    const suppliedId = String(input.id ?? input.memberId ?? '').trim()
    const id = normalizeMemberId(suppliedId || readState()?.profile?.id || slugifyMemberId(name))
    let avatarCells = previous.avatarCells
    if (Object.prototype.hasOwnProperty.call(input, 'avatarCells')) {
      const bytes = decodeAvatarCells(input.avatarCells)
      avatarCells = bytes ? bytes.toString('base64') : null
    }
    if (input.idfExport !== undefined) {
      if (typeof input.idfExport !== 'string') throw new Error('ESP-IDF 路径必须是文字')
      const next = expandHome(input.idfExport)
      if (next && !path.isAbsolute(next)) throw new Error('ESP-IDF export.sh 需要填写绝对路径')
    }
    const settings = { ...storedSettings() }
    if (input.idfExport !== undefined) settings.idfExport = expandHome(input.idfExport)
    const profile = { id, name, title, avatarCells, updatedAt: iso(now) }
    writePrivateJson(storeFile, { version: PROFILE_VERSION, settings, profile })
    return status()
  }

  function clearAvatar() {
    return saveProfile({ ...savedProfile(), avatarCells: null })
  }

  function copySources() {
    const repo = path.join(stageRoot, 'repo')
    fs.rmSync(repo, { recursive: true, force: true })
    fs.rmSync(path.join(stageRoot, 'member-packs'), { recursive: true, force: true })
    fs.mkdirSync(stageRoot, { recursive: true })
    fs.mkdirSync(repo, { recursive: true })
    for (const file of SOURCE_FILES) {
      const from = path.join(sourceRoot, file)
      if (!fs.existsSync(from)) throw new Error(`个性化构建缺少 ${file}`)
      fs.copyFileSync(from, path.join(repo, file))
    }
    for (const dir of SOURCE_DIRS) {
      const from = path.join(sourceRoot, dir)
      if (!fs.existsSync(from)) throw new Error(`个性化构建缺少 ${dir}/`)
      fs.cpSync(from, path.join(repo, dir), {
        recursive: true,
        filter: source => {
          const base = path.basename(source)
          return base !== 'nil_secrets.h' && base !== '__pycache__' && base !== '.DS_Store'
        },
      })
    }
    return repo
  }

  function writeMemberPack(repo, profile) {
    const pack = path.join(stageRoot, 'member-packs', profile.id)
    fs.mkdirSync(pack, { recursive: true })
    const cells = profile.avatarCells ? decodeAvatarCells(profile.avatarCells) : null
    let clips
    if (cells) clips = staticAvatarClips(cells)
    else clips = fs.readFileSync(path.join(sourceRoot, 'main', 'assets', 'nil_avatar_clips.bin'))
    fs.writeFileSync(path.join(pack, 'nil_avatar_clips.bin'), clips, { mode: 0o644 })
    fs.writeFileSync(path.join(pack, 'member.json'), JSON.stringify({
      id: profile.id, name: profile.name, name_zh: profile.name, title: profile.title,
      blufi: `BLUFI_${profile.id}Passport`,
    }, null, 2) + '\n', 'utf8')
  }

  function startBuild(options = {}) {
    if (disposed) throw new Error('插件正在停止')
    if (build && (build.phase === 'staging' || build.phase === 'building')) throw new Error('个性化固件正在生成，请等待完成')
    if (flash.phase === 'flashing') throw new Error('正在烧录，暂时不能开始新的构建')
    if (!firmwareAvailable()) throw new Error('当前安装不包含 Nil Passport 固件源码；请从含固件的仓库安装插件或配置 firmwareRoot')
    const idf = idfExportSelection()
    if (!idf.configured) throw new Error('未找到 ESP-IDF 5.5.3 的 export.sh；请填写其绝对路径后重试')
    const hub = buildHubConfig(options.hub)
    const profile = savedProfile()
    const fingerprint = profileFingerprint(profile)
    const startedAt = iso(now)
    // A failed replacement must not leave an older artifact advertised as
    // current after the plugin reloads.
    try { fs.rmSync(buildMetaFile, { force: true }) } catch { /* best effort */ }
    build = { phase: 'staging', message: '正在准备个性化成员资源…', startedAt, finishedAt: null, artifact: null, size: null, sha256: null, profileId: profile.id, fingerprint }
    flash = { ...flash, phase: 'idle', message: '' }
    const runOptionsBase = { env: process.env, maxOutput: 64 * 1024, onChild: child => { activeChild = child } }
    const redact = text => hub ? String(text).split(hub.deviceToken).join('[redacted]') : String(text)
    buildPromise = (async () => {
      try {
        if (disposed) throw new Error('插件已停止')
        const repo = copySources()
        if (hub) writeHubSecrets(repo, hub)
        writeMemberPack(repo, profile)
        const applied = await run(python, ['tools/nil_apply_member.py', profile.id], {
          ...runOptionsBase, cwd: repo, timeoutMs: 120000,
        })
        if (applied.code !== 0) throw new Error(`写入成员资料失败：${failureText(applied)}`)
        // The 36 px name face falls back to 24 px, while the role uses 14 px.
        // Both smaller faces carry the common GB2312 inventory; reject a
        // profile with a character outside them before spending build time.
        for (const font of ['main/fonts/nil_font_24.c', 'main/fonts/nil_font_14.c']) {
          const glyphs = await run(python, ['tools/check_glyphs.py', '--fonts', font, '--sources', 'main/nil_member.h'], {
            ...runOptionsBase, cwd: repo, timeoutMs: 120000,
          })
          if (glyphs.code !== 0) {
            throw new Error(`资料含有当前字库不支持的字符（${font}）：${failureText(glyphs)}`)
          }
        }
        if (disposed) throw new Error('插件已停止')
        build = { ...build, phase: 'building', message: '正在编译个性化固件，首次构建可能需要几分钟…' }
        const script = 'source "$1" >/dev/null 2>&1 && exec bash tools/validate.sh --firmware'
        const result = await run('/bin/bash', ['-lc', script, 'ai-passport-build', idf.path], {
          ...runOptionsBase, cwd: repo, timeoutMs: 45 * 60 * 1000,
        })
        activeChild = null
        if (result.code !== 0) throw new Error(`固件构建失败：${failureText(result)}`)
        const artifact = path.join(repo, BUILD_OUTPUT)
        if (!artifactExists(artifact)) throw new Error('构建完成但没有找到合并固件')
        const bytes = fs.readFileSync(artifact)
        const sha256 = crypto.createHash('sha256').update(bytes).digest('hex')
        build = {
          ...build, phase: 'ready', message: '个性化固件已生成', finishedAt: iso(now),
          artifact, size: bytes.length, sha256, profileId: profile.id, fingerprint,
        }
        writePrivateJson(buildMetaFile, build)
      } catch (error) {
        activeChild = null
        build = { ...build, phase: 'failed', message: redact(error?.message || error).slice(-1000), finishedAt: iso(now) }
      } finally {
        buildPromise = null
      }
    })()
    return { build: currentBuild() }
  }

  function waitForBuild() { return buildPromise || Promise.resolve() }

  function startFlash({ port, confirm = false } = {}) {
    if (disposed) throw new Error('插件正在停止')
    if (confirm !== true) throw new Error('需要明确确认后才能烧录到工牌')
    if (build?.phase === 'staging' || build?.phase === 'building' || flash.phase === 'flashing') throw new Error('已有构建或烧录正在进行')
    const built = currentBuild()
    if (built.phase !== 'ready' || !built.artifact) throw new Error('还没有可烧录的个性化固件，请先生成固件')
    if (built.stale) throw new Error('保存的资料已变化，请重新生成固件后再烧录')
    const selected = serialReader().find(item => item?.path === port)
    if (!selected) throw new Error('所选串口当前不可用；请重新插好 USB 数据线并刷新状态')
    const idf = idfExportSelection()
    if (!idf.configured) throw new Error('未找到 ESP-IDF 5.5.3 的 export.sh；请填写其绝对路径')
    flash = { phase: 'flashing', message: `正在写入 ${selected.name || port}…`, port, startedAt: iso(now), finishedAt: null }
    const script = 'source "$1" >/dev/null 2>&1 && exec python -m esptool --chip esp32c3 --port "$2" --baud 460800 write_flash 0x0 "$3"'
    flashPromise = (async () => {
      try {
        const result = await run('/bin/bash', ['-lc', script, 'ai-passport-flash', idf.path, port, built.artifact], {
          env: process.env, timeoutMs: 10 * 60 * 1000, maxOutput: 64 * 1024, onChild: child => { activeChild = child },
        })
        activeChild = null
        if (result.code !== 0) throw new Error(`烧录失败：${failureText(result)}`)
        flash = { ...flash, phase: 'done', message: '烧录完成。工牌会重启，原有 Wi-Fi 等本机设置可能已恢复默认。', finishedAt: iso(now) }
      } catch (error) {
        activeChild = null
        flash = { ...flash, phase: 'failed', message: String(error?.message || error).slice(-1000), finishedAt: iso(now) }
      } finally {
        flashPromise = null
      }
    })()
    return { flash: { ...flash } }
  }

  function waitForFlash() { return flashPromise || Promise.resolve() }

  function dispose() {
    disposed = true
    try { activeChild?.kill('SIGTERM') } catch { /* best effort */ }
    activeChild = null
  }

  return { status, saveProfile, clearAvatar, startBuild, waitForBuild, startFlash, waitForFlash, dispose }
}

export { profileFingerprint }
