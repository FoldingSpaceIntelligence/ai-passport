/**
 * Host-side companion state for an AI Passport badge.
 *
 * Secrets (the passport device bearer) stay in a 0600 file under the DSH home
 * directory and are never returned to the browser. This module only talks to
 * the public Context Hub passport and enrollment endpoints.
 */
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import { execFileSync } from 'node:child_process'

export const DEFAULT_ENDPOINT = 'https://context.foldingspace.tech'
export const DEFAULT_ENROLLMENT_SECONDS = 24 * 60 * 60
export const OFFICIAL_GUIDE_URL = 'https://ai-passport.folotoy.cn/guides/getting-started/'
export const OFFICIAL_MINI_PROGRAM_URL = 'weixin://dl/business/?appid=wxd2a90fe8e2accc23&path=pages/index/index&env_version=release'

const DEVICE_ID_RE = /^[A-Za-z0-9_.:-]{4,80}$/
const NOTIFICATION_ID_RE = /^ntf_[a-f0-9]+$/

export function errorMessage(error) {
  return String(error?.message || error).slice(0, 1200)
}

export function passportHome(config = {}) {
  const configured = typeof config.homeDir === 'string' && config.homeDir.trim()
  return configured ? path.resolve(configured) : path.join(os.homedir(), '.dsh', 'ai-passport')
}

export function passportStateFile(config = {}) {
  const configured = typeof config.stateFile === 'string' && config.stateFile.trim()
  return configured ? path.resolve(configured) : path.join(passportHome(config), 'state.json')
}

export function companyNetworksFile(config = {}) {
  const configured = typeof config.companyNetworksFile === 'string' && config.companyNetworksFile.trim()
  return configured ? path.resolve(configured) : path.join(os.homedir(), '.dsh', 'agent-company', 'context-networks.json')
}

/** Normalize a gateway URL. Public gateways require TLS; loopback development may use HTTP. */
export function normalizeEndpoint(raw) {
  let url
  try { url = new URL(String(raw || '').trim()) } catch { throw new Error('Context Hub 网关地址无效') }
  const loopback = ['127.0.0.1', 'localhost', '[::1]', '::1'].includes(url.hostname)
  if (url.protocol !== 'https:' && !(url.protocol === 'http:' && loopback)) {
    throw new Error('Context Hub 网关必须使用 HTTPS（本机开发地址可用 HTTP）')
  }
  if (url.username || url.password) throw new Error('Context Hub 网关地址不能包含用户名或密码')
  return `${url.protocol}//${url.host}`
}

export function suggestedDeviceId(portPath) {
  const base = path.basename(String(portPath || 'badge')).replace(/^(cu|tty)\./i, '')
  const slug = base.toLowerCase().replace(/[^a-z0-9_.:-]+/g, '-').replace(/^-+|-+$/g, '')
  return (`ai-passport-${slug || 'badge'}`).slice(0, 80)
}

/**
 * Best-effort serial discovery without a native dependency.
 * It deliberately excludes Bluetooth incoming/debug ports and only looks at
 * USB modem/USB UART names. The returned path is shown to the owner for setup.
 */
export function discoverSerialPorts({
  platform = process.platform,
  devDir = '/dev',
  readdirImpl = fs.readdirSync,
  execFileImpl = execFileSync,
} = {}) {
  try {
    if (platform === 'win32') {
      const output = String(execFileImpl('powershell.exe', ['-NoProfile', '-Command', '[System.IO.Ports.SerialPort]::GetPortNames()'], {
        encoding: 'utf8', timeout: 3000, windowsHide: true,
      }) || '')
      return output.split(/\r?\n/).map(line => line.trim()).filter(line => /^COM\d+$/i.test(line)).sort()
        .map(name => ({ path: name, name, deviceIdHint: `ai-passport-${name.toLowerCase()}` }))
    }
  } catch { return [] }
  try {
    const names = readdirImpl(devDir)
    const serial = Array.from(names).map(String).filter(name => platform === 'darwin'
      ? /^cu\.(usbmodem|usbserial|wchusbserial|SLAB_USBtoUART)/i.test(name)
      : platform === 'linux' && /^tty(?:ACM|USB)\d+$/i.test(name)).sort()
    return serial.map(name => {
      const portPath = path.join(devDir, name)
      return { path: portPath, name, deviceIdHint: suggestedDeviceId(portPath) }
    })
  } catch { return [] }
}

function publicBinding(binding) {
  if (!binding || typeof binding !== 'object' || !binding.deviceToken) return null
  return {
    endpoint: binding.endpoint,
    deviceId: binding.deviceId,
    deviceName: binding.deviceName,
    joinedAt: binding.joinedAt,
    network: binding.network ? { id: binding.network.id, name: binding.network.name } : null,
    person: binding.person ? { id: binding.person.id, name: binding.person.name } : null,
    device: binding.device ? {
      id: binding.device.id, deviceId: binding.device.deviceId, name: binding.device.name,
      status: binding.device.status, organizationId: binding.device.organizationId || null,
    } : null,
  }
}

function publicPending(pending) {
  if (!pending || typeof pending !== 'object' || !pending.flowId) return null
  return {
    verificationUrl: pending.verificationUrl,
    userCode: pending.userCode || '',
    expiresAt: pending.expiresAt,
    deviceId: pending.deviceId,
    deviceName: pending.deviceName,
    startedAt: pending.startedAt,
  }
}

function readState(file) {
  try {
    const value = JSON.parse(fs.readFileSync(file, 'utf8'))
    return value && value.version === 1 && typeof value === 'object' ? value : { version: 1 }
  } catch { return { version: 1 } }
}

function writeState(file, value) {
  const dir = path.dirname(file)
  fs.mkdirSync(dir, { recursive: true, mode: 0o700 })
  try { fs.chmodSync(dir, 0o700) } catch { /* best effort on platforms without POSIX modes */ }
  const temp = `${file}.${process.pid}.${Date.now()}.tmp`
  fs.writeFileSync(temp, JSON.stringify(value, null, 2) + '\n', { mode: 0o600 })
  try { fs.chmodSync(temp, 0o600) } catch { /* best effort */ }
  fs.renameSync(temp, file)
}

function requireObject(value) {
  if (!value || typeof value !== 'object' || Array.isArray(value)) throw new Error('网关返回了无法识别的数据')
  return value
}

function pickPerson(value) {
  return value ? { id: String(value.id || ''), name: String(value.name || '') } : null
}

function normalizeNotification(item) {
  if (!item || typeof item !== 'object') return null
  const delivery = Array.isArray(item.deliveries) ? item.deliveries.find(entry => entry?.channel === 'passport') : null
  return {
    id: String(item.id || ''),
    kind: String(item.kind || 'notice'),
    title: String(item.title || ''),
    body: String(item.body || ''),
    refId: item.refId ? String(item.refId) : null,
    status: String(item.status || 'queued'),
    createdAt: item.createdAt || null,
    deliveryStatus: String(delivery?.status || 'queued'),
    deliveredAt: delivery?.deliveredAt || null,
    ackedAt: delivery?.ackedAt || null,
    acked: Boolean(delivery?.ackedAt),
  }
}

async function requestJson(url, { fetchImpl, method = 'GET', token = '', body, timeoutMs = 20000 } = {}) {
  if (typeof fetchImpl !== 'function') throw new Error('当前 DSH 运行环境没有可用的 fetch')
  const controller = new AbortController()
  const timer = setTimeout(() => controller.abort(), timeoutMs)
  timer.unref?.()
  try {
    const headers = { accept: 'application/json' }
    if (token) headers.authorization = `Bearer ${token}`
    if (body !== undefined) headers['content-type'] = 'application/json'
    const response = await fetchImpl(url, {
      method, headers, ...(body !== undefined ? { body: JSON.stringify(body) } : {}), signal: controller.signal,
    })
    let data = null
    try { data = typeof response.json === 'function' ? await response.json() : JSON.parse(await response.text()) } catch { /* handled below */ }
    if (!response.ok || !data || data.ok !== true) throw new Error(data?.error || `HTTP ${response.status}`)
    return data
  } catch (error) {
    if (error?.name === 'AbortError') throw new Error('连接 Context Hub 超时，请检查网络后重试')
    throw error
  } finally { clearTimeout(timer) }
}

export function createAiPassport({
  config = {},
  fetchImpl = globalThis.fetch,
  now = () => Date.now(),
  serialReader = discoverSerialPorts,
} = {}) {
  const stateFile = passportStateFile(config)
  const companyFile = companyNetworksFile(config)

  function companyAdmins() {
    let source
    try { source = JSON.parse(fs.readFileSync(companyFile, 'utf8')) } catch { return [] }
    const entries = source && typeof source.companies === 'object' ? source.companies : {}
    const result = []
    for (const [id, entry] of Object.entries(entries)) {
      if (!entry || typeof entry !== 'object' || typeof entry.token !== 'string' || !entry.token) continue
      if (entry.networkRole !== 'admin') continue
      let endpoint
      try { endpoint = normalizeEndpoint(entry.endpoint) } catch { continue }
      const company = String(entry.memberName || entry.ownerName || entry.networkName || '已入网公司')
      const network = String(entry.networkName || '')
      result.push({ id, label: `${company}${network ? ` · ${network}` : ''} · 管理员`, endpoint, networkName: network })
    }
    return result.sort((a, b) => a.label.localeCompare(b.label, 'zh-CN'))
  }

  function status() {
    const state = readState(stateFile)
    let ports = []
    try { ports = serialReader() || [] } catch { ports = [] }
    return {
      defaultEndpoint: DEFAULT_ENDPOINT,
      guideUrl: OFFICIAL_GUIDE_URL,
      miniProgramUrl: OFFICIAL_MINI_PROGRAM_URL,
      ports,
      companyAdmins: companyAdmins(),
      binding: publicBinding(state.binding),
      pending: publicPending(state.pending),
    }
  }

  async function createEnrollmentCode({ companyId, title = '', expiresInSec = DEFAULT_ENROLLMENT_SECONDS } = {}) {
    let source
    try { source = JSON.parse(fs.readFileSync(companyFile, 'utf8')) } catch { throw new Error('没有找到本机 Agent Company 的 Context Hub 入网凭据') }
    const entry = source?.companies && typeof source.companies === 'object' ? source.companies[String(companyId || '')] : null
    if (!entry?.token || entry.networkRole !== 'admin') throw new Error('所选公司不是网络管理员，不能生成工牌入网码')
    const endpoint = normalizeEndpoint(entry.endpoint)
    const role = String(title || '').trim()
    if (role.length > 100) throw new Error('职位/称谓不能超过 100 个字')
    const requested = Number(expiresInSec)
    const seconds = Number.isFinite(requested) ? Math.max(300, Math.min(30 * 24 * 3600, Math.round(requested))) : DEFAULT_ENROLLMENT_SECONDS
    const result = await requestJson(`${endpoint}/v1/passport/enrollment-codes`, {
      fetchImpl, method: 'POST', token: entry.token, body: { ...(role ? { title: role } : {}), expiresInSec: seconds },
    })
    if (typeof result.code !== 'string' || !result.code) throw new Error('网关没有返回工牌入网码')
    return {
      code: result.code,
      expiresAt: result.enrollment?.expiresAt || new Date(now() + seconds * 1000).toISOString(),
      organizationId: result.enrollment?.organizationId || null,
      expiresInSec: seconds,
      companyLabel: String(entry.memberName || entry.ownerName || entry.networkName || '公司'),
    }
  }

  async function beginEnrollment({ endpoint, code, deviceId, deviceName = 'AI Passport' } = {}) {
    const state = readState(stateFile)
    if (publicBinding(state.binding)) throw new Error('本机已绑定一台工牌；请先清除本机绑定再重新入网')
    const normalized = normalizeEndpoint(endpoint)
    const enrollmentCode = String(code || '').trim()
    if (!enrollmentCode) throw new Error('请输入管理员生成的一次性入网码')
    if (enrollmentCode.length > 200) throw new Error('入网码格式不正确')
    const id = String(deviceId || '').trim()
    if (!DEVICE_ID_RE.test(id)) throw new Error('设备 ID 需为 4–80 位字母、数字或 _. : -')
    const name = String(deviceName || '').trim()
    if (!name || name.length > 80) throw new Error('设备名称需为 1–80 个字')
    const result = await requestJson(`${normalized}/v1/passport/enroll`, {
      fetchImpl, method: 'POST', body: { deviceId: id, name, code: enrollmentCode },
    })
    if (typeof result.flowId !== 'string' || !result.flowId) throw new Error('网关没有返回授权流程')
    let verificationUrl
    try {
      const url = new URL(String(result.verificationUrl || ''))
      if (url.protocol !== 'https:' && !(url.protocol === 'http:' && ['127.0.0.1', 'localhost', '::1', '[::1]'].includes(url.hostname))) throw new Error()
      verificationUrl = url.href
    } catch { throw new Error('网关没有返回安全的飞书授权地址') }
    const ttl = Number(result.expiresIn)
    const expiresAt = new Date(now() + (Number.isFinite(ttl) && ttl > 0 ? ttl : 600) * 1000).toISOString()
    const pending = {
      endpoint: normalized, flowId: result.flowId, verificationUrl,
      userCode: String(result.userCode || ''), expiresAt, startedAt: new Date(now()).toISOString(),
      deviceId: id, deviceName: name,
    }
    writeState(stateFile, { version: 1, pending })
    return { pending: publicPending(pending) }
  }

  async function pollEnrollment() {
    const state = readState(stateFile)
    const pending = publicPending(state.pending)
    if (!pending) return { status: 'idle', binding: publicBinding(state.binding) }
    let result
    try {
      result = await requestJson(`${state.pending.endpoint}/v1/passport/enroll/poll?flowId=${encodeURIComponent(state.pending.flowId)}`, { fetchImpl })
    } catch (error) {
      if (/邀请码|入网码|失效|过期|expired/i.test(errorMessage(error))) {
        writeState(stateFile, { version: 1 })
        return { status: 'expired' }
      }
      throw error
    }
    if (result.status === 'approved') {
      if (typeof result.deviceToken !== 'string' || !result.deviceToken) throw new Error('网关批准了授权但没有返回工牌令牌')
      const binding = {
        deviceToken: result.deviceToken,
        endpoint: state.pending.endpoint,
        deviceId: state.pending.deviceId,
        deviceName: state.pending.deviceName,
        joinedAt: new Date(now()).toISOString(),
        network: result.network ? { id: result.network.id, name: result.network.name } : null,
        person: pickPerson(result.person),
        device: result.device ? {
          id: result.device.id, deviceId: result.device.deviceId, name: result.device.name,
          status: result.device.status, organizationId: result.device.organizationId || null,
        } : null,
      }
      writeState(stateFile, { version: 1, binding })
      return { status: 'approved', binding: publicBinding(binding) }
    }
    if (result.status === 'expired') {
      writeState(stateFile, { version: 1 })
      return { status: 'expired' }
    }
    return { status: result.status === 'pending' ? 'pending' : 'expired', expiresIn: result.expiresIn }
  }

  function cancelPending() {
    const state = readState(stateFile)
    writeState(stateFile, state.binding ? { version: 1, binding: state.binding } : { version: 1 })
    return { pending: null }
  }

  function clearBinding() {
    try { fs.rmSync(stateFile, { force: true }) } catch { /* best effort; caller can retry */ }
    return { binding: null, pending: null }
  }

  // Host-internal bridge for the personalization builder. The device bearer is
  // never placed in status or an HTTP response; startBuild writes it only into
  // the ignored, temporary firmware header used for that build.
  function hubDeviceConfig() {
    const binding = readState(stateFile).binding
    if (!publicBinding(binding)) return null
    return { endpoint: binding.endpoint, deviceToken: binding.deviceToken }
  }

  async function listNotifications() {
    const state = readState(stateFile)
    const binding = state.binding
    if (!publicBinding(binding)) throw new Error('尚未在 Context Hub 绑定电子工牌')
    let result
    try {
      result = await requestJson(`${binding.endpoint}/v1/passport/notifications`, { fetchImpl, token: binding.deviceToken })
    } catch (error) {
      if (/token|401|unauthor/i.test(errorMessage(error))) throw new Error('电子工牌令牌已失效或已撤销，请清除本机绑定后重新入网')
      throw error
    }
    const notifications = (Array.isArray(result.notifications) ? result.notifications : []).map(normalizeNotification).filter(item => item?.id).reverse()
    return { notifications, unread: notifications.filter(item => !item.acked).length }
  }

  async function ackNotification(id) {
    if (!NOTIFICATION_ID_RE.test(String(id || ''))) throw new Error('通知 ID 不正确')
    const state = readState(stateFile)
    const binding = state.binding
    if (!publicBinding(binding)) throw new Error('尚未在 Context Hub 绑定电子工牌')
    const result = await requestJson(`${binding.endpoint}/v1/passport/notifications/${id}/ack`, { fetchImpl, method: 'POST', token: binding.deviceToken })
    return { notification: normalizeNotification(result.notification) }
  }

  return {
    stateFile, companyFile,
    status, companyAdmins, createEnrollmentCode, beginEnrollment, pollEnrollment,
    cancelPending, clearBinding, hubDeviceConfig, listNotifications, ackNotification,
  }
}
