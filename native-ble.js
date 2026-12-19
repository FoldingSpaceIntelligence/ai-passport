/**
 * Direct macOS CoreBluetooth transport for DSH's own provisioning panel.
 *
 * A tiny bundled Swift helper owns the central role and exchanges JSON lines
 * with the DSH Host. All BluFi framing/crypto stays in blufi.js.
 */
import fs from 'node:fs'
import os from 'node:os'
import path from 'node:path'
import crypto from 'node:crypto'
import { spawn, execFile } from 'node:child_process'
import { promisify } from 'node:util'
import { fileURLToPath } from 'node:url'
import { BlufiV1Session } from './blufi.js'
import { passportHome } from './passport.js'

const execFileAsync = promisify(execFile)
const SOURCE = fileURLToPath(new URL('./native/darwin/AIPassportBLE.swift', import.meta.url))
const INFO = `<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleIdentifier</key><string>tech.foldingspace.ai-passport.ble</string>
<key>CFBundleDisplayName</key><string>AI Passport BLE</string>
<key>CFBundleName</key><string>AI Passport BLE</string>
<key>CFBundleExecutable</key><string>AIPassportBLE</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>LSMinimumSystemVersion</key><string>12.0</string>
<key>NSBluetoothAlwaysUsageDescription</key><string>Connect to an AI Passport badge for local Bluetooth Wi-Fi setup.</string>
<key>NSBluetoothPeripheralUsageDescription</key><string>Connect to an AI Passport badge for local Bluetooth Wi-Fi setup.</string>
</dict></plist>
`

const sleep = ms => new Promise(resolve => setTimeout(resolve, ms))

export function nativeBleApp(config = {}) {
  return path.join(passportHome(config), 'native', 'AIPassportBLE.app')
}

function helperExecutable(config = {}) { return path.join(nativeBleApp(config), 'Contents', 'MacOS', 'AIPassportBLE') }

/** Build the tiny macOS helper on first use, cached under the DSH ai-passport state directory. */
export async function ensureNativeHelper(config = {}) {
  if (process.platform !== 'darwin') throw new Error('DSH 内直接蓝牙配网当前仅支持 macOS；请使用浏览器备用配网')
  const app = nativeBleApp(config)
  const executable = helperExecutable(config)
  const source = fs.readFileSync(SOURCE)
  const fingerprint = crypto.createHash('sha256').update(source).update(INFO).digest('hex')
  const stamp = `${app}.source-sha256`
  if (fs.existsSync(executable) && fs.existsSync(stamp) && fs.readFileSync(stamp, 'utf8') === fingerprint) return executable
  const dir = path.dirname(app)
  fs.mkdirSync(dir, { recursive: true, mode: 0o700 })
  const staging = path.join(dir, `build-${process.pid}-${Date.now()}`)
  fs.mkdirSync(path.join(staging, 'Contents', 'MacOS'), { recursive: true })
  const stagedExecutable = path.join(staging, 'Contents', 'MacOS', 'AIPassportBLE')
  try {
    await execFileAsync('xcrun', ['swiftc', '-O', '-swift-version', '5', SOURCE, '-o', stagedExecutable], { timeout: 120000, maxBuffer: 2 * 1024 * 1024 })
    fs.writeFileSync(path.join(staging, 'Contents', 'Info.plist'), INFO)
    fs.chmodSync(stagedExecutable, 0o755)
    await execFileAsync('codesign', ['--force', '--deep', '--sign', '-', staging], { timeout: 30000 })
    fs.rmSync(app, { recursive: true, force: true })
    fs.renameSync(staging, app)
    fs.writeFileSync(stamp, fingerprint, { mode: 0o600 })
    return executable
  } catch (error) {
    fs.rmSync(staging, { recursive: true, force: true })
    throw new Error(`构建 macOS 蓝牙助手失败：${String(error?.stderr || error?.message || error).slice(0, 400)}`)
  }
}

class HelperClient {
  constructor(executable) {
    this.executable = executable
    this.child = null
    this.nextId = 1
    this.pending = new Map()
    this.listeners = new Set()
    this.ready = null
    this.stderr = ''
  }

  async start() {
    if (this.child && !this.child.killed) return this.ready
    this.child = spawn(this.executable, [], { stdio: ['pipe', 'pipe', 'pipe'] })
    this.stderr = ''
    this.child.stderr.on('data', chunk => { this.stderr = (this.stderr + chunk.toString()).slice(-2000) })
    const rl = (await import('node:readline')).createInterface({ input: this.child.stdout })
    rl.on('line', line => {
      let message
      try { message = JSON.parse(line) } catch { return }
      if (message.id !== undefined && this.pending.has(message.id)) {
        const pending = this.pending.get(message.id)
        this.pending.delete(message.id)
        clearTimeout(pending.timer)
        if (message.ok === false) pending.reject(new Error(message.error || 'CoreBluetooth helper 操作失败'))
        else pending.resolve(message)
      }
      for (const listener of this.listeners) {
        try { listener(message) } catch { /* a listener must not break the helper loop */ }
      }
    })
    this.child.once('exit', (code, signal) => {
      for (const pending of this.pending.values()) {
        clearTimeout(pending.timer)
        pending.reject(new Error(`CoreBluetooth helper 已退出（${signal || code}）`))
      }
      this.pending.clear()
      this.child = null
    })
    this.ready = new Promise((resolve, reject) => {
      const timer = setTimeout(() => { cleanup(); reject(new Error('等待 macOS 蓝牙权限/适配器超时；请在系统设置→隐私与安全性→蓝牙中允许 AI Passport BLE')) }, 12000)
      const listener = message => {
        if (message.event === 'state' && message.state === 'poweredOn') { cleanup(); resolve() }
        else if (message.event === 'state' && ['unauthorized', 'poweredOff', 'unsupported'].includes(message.state)) {
          cleanup(); reject(new Error(`蓝牙不可用：${message.state}`))
        }
      }
      const cleanup = () => { clearTimeout(timer); this.listeners.delete(listener) }
      this.listeners.add(listener)
    })
    return this.ready
  }

  onMessage(listener) { this.listeners.add(listener); return () => this.listeners.delete(listener) }

  request(command, payload = {}, timeoutMs = 8000) {
    if (!this.child) return Promise.reject(new Error('CoreBluetooth helper 未运行'))
    const id = this.nextId++
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => {
        this.pending.delete(id)
        reject(new Error(`CoreBluetooth helper 命令超时：${command}`))
      }, timeoutMs)
      this.pending.set(id, { resolve, reject, timer })
      this.child.stdin.write(JSON.stringify({ cmd: command, ...payload, id }) + '\n')
    })
  }

  async stop() {
    const child = this.child
    if (!child) return
    try { this.request('quit', {}, 1500).catch(() => {}) } catch { /* already gone */ }
    await Promise.race([new Promise(resolve => child.once('exit', resolve)), sleep(1800)])
    if (this.child) this.child.kill()
  }
}

export function createNativeBle({ config = {}, platform = process.platform, ensureExecutable = () => ensureNativeHelper(config) } = {}) {
  let client = null
  let lastResult = null

  function status() {
    return {
      supported: platform === 'darwin',
      ready: Boolean(client?.child),
      result: lastResult ? { ...lastResult } : null,
    }
  }

  async function getClient() {
    if (platform !== 'darwin') throw new Error('DSH 内直接蓝牙配网当前仅支持 macOS；可展开浏览器备用配网')
    const executable = await ensureExecutable()
    if (!client) client = new HelperClient(executable)
    await client.start()
    return client
  }

  async function scan({ durationMs = 6000 } = {}) {
    const bridge = await getClient()
    const devices = new Map()
    let resolveDone
    const done = new Promise(resolve => { resolveDone = resolve })
    const off = bridge.onMessage(message => {
      if (message.event === 'device' && typeof message.id === 'string') {
        const existing = devices.get(message.id)
        if (!existing || message.rssi > existing.rssi) {
          devices.set(message.id, { deviceId: message.id, name: message.name || 'BLUFI device', rssi: Number(message.rssi) })
        }
      } else if (message.event === 'scan_done') resolveDone()
    })
    try {
      await bridge.request('scan_start', { durationMs })
      await Promise.race([done, sleep(Math.max(1500, Math.min(20000, Number(durationMs) || 6000)) + 1600)])
      return { devices: [...devices.values()].sort((a, b) => b.rssi - a.rssi) }
    } finally { off() }
  }

  async function provision({ deviceId, ssid, password = '', timeoutMs = 45000 } = {}) {
    if (typeof deviceId !== 'string' || !deviceId) throw new Error('请先扫描并选择一个 AI Passport')
    if (typeof ssid !== 'string' || !ssid || Buffer.byteLength(ssid, 'utf8') > 32) throw new Error('请输入 2.4 GHz Wi‑Fi 名称（最多 32 字节）')
    const bridge = await getClient()
    let session
    try { session = new BlufiV1Session({ ssid, password }) } catch (error) { throw error }
    let failure = null
    let writeChain = Promise.resolve()
    let withoutResponse = true
    const writeFrame = async frame => {
      await bridge.request('write', { data: Buffer.from(frame).toString('base64'), withoutResponse }, 7000)
      await sleep(12)
    }
    const enqueue = task => {
      const run = writeChain.then(task)
      writeChain = run.catch(error => { failure ||= error })
      return run
    }
    let off = () => {}
    try {
      const ready = await bridge.request('connect', { deviceId }, 12000)
      withoutResponse = ready.writeWithoutResponse !== false
      off = bridge.onMessage(message => {
        if (message.event === 'notification' && typeof message.data === 'string') {
          void enqueue(async () => {
            if (failure) return
            const frames = session.feed(Buffer.from(message.data, 'base64'))
            for (const frame of frames) await writeFrame(frame)
          }).catch(() => {})
        } else if (message.event === 'disconnected') {
          if (!['connected', 'failed', 'error'].includes(session.state)) {
            failure ||= new Error('工牌蓝牙连接已断开，请重新扫描后再试')
          }
        } else if (message.event === 'error') {
          failure ||= new Error(message.message || 'CoreBluetooth 错误')
        }
      })
      await enqueue(async () => {
        for (const frame of session.begin()) await writeFrame(frame)
      })
      if (failure) throw failure
      const deadline = Date.now() + Math.max(10000, Math.min(90000, Number(timeoutMs) || 45000))
      let nextPoll = 0
      while (Date.now() < deadline) {
        await sleep(150)
        if (failure) throw failure
        if (['connected', 'failed', 'error'].includes(session.state)) break
        if (session.encrypted && Date.now() >= nextPoll) {
          nextPoll = Date.now() + 1800
          void enqueue(async () => {
            if (failure || ['connected', 'failed', 'error'].includes(session.state)) return
            for (const frame of session.requestStatus()) await writeFrame(frame)
          }).catch(() => {})
        }
      }
      if (failure) throw failure
      if (!['connected', 'failed', 'error'].includes(session.state)) {
        session.lastError = '等待工牌连接 Wi‑Fi 超时，请检查 2.4 GHz 信号后重试'
        session.state = 'error'
      }
      await writeChain.catch(() => {})
      lastResult = {
        state: session.state,
        ssid: session.wifi?.ssid || ssid,
        reason: session.lastError || '',
        finishedAt: new Date().toISOString(),
      }
      return { state: session.state, wifi: session.wifi || null, error: session.lastError || null }
    } catch (error) {
      const reason = String(error?.message || error).slice(0, 500)
      lastResult = { state: 'error', ssid, reason, finishedAt: new Date().toISOString() }
      return { state: 'error', wifi: session.wifi || null, error: reason }
    } finally {
      off()
      try { await bridge.request('disconnect', {}, 2500) } catch { /* best effort */ }
    }
  }

  async function stop() {
    if (!client) return
    await client.stop()
    client = null
  }

  return { status, scan, provision, stop }
}
