/**
 * Espressif BluFi v1 central protocol for the AI Passport badge.
 *
 * This is a clean-room Node implementation of the public BluFi framing and
 * the classic 1024-bit DH + MD5 + AES-128-CFB security mode used by the
 * current badge firmware. The browser provisioner only moves GATT bytes; all
 * cryptography and state stay in this module on the DSH Host.
 */
import crypto from 'node:crypto'

export const BLUFI_SERVICE_UUID = '0000ffff-0000-1000-8000-00805f9b34fb'
export const BLUFI_WRITE_UUID = '0000ff01-0000-1000-8000-00805f9b34fb'
export const BLUFI_NOTIFY_UUID = '0000ff02-0000-1000-8000-00805f9b34fb'

export const BLUFI_TYPE = { CTRL: 0, DATA: 1 }
export const BLUFI_CTRL = {
  ACK: 0x00, SET_SEC_MODE: 0x01, SET_OP_MODE: 0x02, CONNECT_WIFI: 0x03,
  DISCONNECT_WIFI: 0x04, GET_WIFI_STATUS: 0x05, DISCONNECT_STA: 0x06,
  GET_VERSION: 0x07, DISCONNECT_BLE: 0x08, GET_WIFI_LIST: 0x09,
}
export const BLUFI_DATA = {
  NEG: 0x00, WIFI_BSSID: 0x01, WIFI_SSID: 0x02, WIFI_PASSWORD: 0x03,
  WIFI_STATE: 0x0f, VERSION: 0x10, WIFI_LIST: 0x11, ERROR: 0x12, CUSTOM: 0x13,
}

export const BLUFI_ERROR_NAMES = {
  0x00: 'data format error', 0x01: 'data format error', 0x02: 'checksum error',
  0x03: 'encryption error', 0x04: 'initialization error', 0x05: 'DH parameter error',
  0x06: 'read DH parameter error', 0x07: 'DH key error', 0x08: 'read public key error',
  0x09: 'set security error', 0x0a: 'network error', 0x0b: 'Wi-Fi scan error',
}

// The 1024-bit Oakley group II prime used by Espressif's BluFi v1 clients.
const DH_P_HEX = [
  'cf5cf5c38419a724957ff5dd323b9c45c3cdd261eb740f69aa94b8bb1a5c9640',
  '9153bd76b24222d03274e4725a5406092e9e82e9135c643cae98132b0d95f7d6',
  '5347c68afc1e677da90e51bbab5f5cf429c291b4ba39c6b2dc5e8c7231e46aa7',
  '728e87664532cdf547be20c9a3fa8342be6e34371a27c06f7dc0edddd2f86373',
].join('')

const CRC_TABLE = (() => {
  const table = []
  for (let i = 0; i < 256; i++) {
    let crc = i << 8
    for (let bit = 0; bit < 8; bit++) crc = (crc & 0x8000) ? ((crc << 1) ^ 0x1021) : (crc << 1)
    table.push(crc & 0xffff)
  }
  return table
})()

/** CRC-16 used by BluFi: initial value is inverted and the result is inverted. */
export function crc16(data, initial = 0) {
  let crc = (~initial) & 0xffff
  for (const byte of data) crc = (CRC_TABLE[((crc >> 8) ^ byte) & 0xff] ^ (crc << 8)) & 0xffff
  return (~crc) & 0xffff
}

export function stripLeadingZeros(buffer) {
  let offset = 0
  while (offset < buffer.length - 1 && buffer[offset] === 0) offset++
  return buffer.subarray(offset)
}

export function blufiSessionKey(sharedSecret) {
  return crypto.createHash('md5').update(stripLeadingZeros(sharedSecret)).digest()
}

export function aesCfb(key, sequence, data, encrypt = true) {
  const iv = Buffer.alloc(16)
  iv[0] = sequence & 0xff
  const cipher = encrypt
    ? crypto.createCipheriv('aes-128-cfb', key, iv)
    : crypto.createDecipheriv('aes-128-cfb', key, iv)
  cipher.setAutoPadding(false)
  return Buffer.concat([cipher.update(data), cipher.final()])
}

function typeSubtype(type, subtype) { return ((subtype << 2) | type) & 0xff }
function frameControl({ encrypted = false, checksum = false, requireAck = false, fragment = false, direction = 'out' } = {}) {
  let value = 0
  if (encrypted) value |= 1
  if (checksum) value |= 2
  if (direction === 'in') value |= 4
  if (requireAck) value |= 8
  if (fragment) value |= 16
  return value
}

/** Classify a BluFi error code into a short readable message. */
export function blufiError(errorCode) {
  return BLUFI_ERROR_NAMES[errorCode] || `BluFi error 0x${Number(errorCode).toString(16).padStart(2, '0')}`
}

/**
 * Stateful BluFi v1 central. `begin()` returns the initial frames and
 * `feed(rawNotification)` consumes one GATT notification and returns the
 * frames that should be written next.
 */
export class BlufiV1Session {
  constructor({ ssid = '', password = '', maxFrameBytes = 20, randomBytes = crypto.randomBytes } = {}) {
    if (Buffer.byteLength(ssid, 'utf8') > 32) throw new Error('Wi-Fi SSID 不能超过 32 字节')
    if (Buffer.byteLength(password, 'utf8') > 64) throw new Error('Wi-Fi 密码不能超过 64 字节')
    this.ssid = Buffer.from(ssid, 'utf8')
    this.password = Buffer.from(password, 'utf8')
    this.maxFrameBytes = maxFrameBytes
    this.dh = crypto.createDiffieHellman(Buffer.from(DH_P_HEX, 'hex'), 2)
    this.dh.setPrivateKey(randomBytes(128))
    this.dh.generateKeys()
    this.publicKey = this.dh.getPublicKey()
    this.key = null
    this.encrypted = false
    this.checksum = false
    this.sendSequence = 0
    this.readSequence = 0
    this.fragments = new Map()
    this.state = 'idle'
    this.wifi = null
    this.version = null
    this.networks = []
    this.lastError = null
    this.framesBuilt = false
  }

  _nextSequence() { return this.sendSequence++ & 0xff }

  _plainFrame(type, subtype, payload, { encrypted = false, checksum = false, padPlain = false } = {}) {
    const seq = this._nextSequence()
    const frameCtrl = frameControl({ encrypted, checksum })
    const body = padPlain ? payload : payload
    let checksumBytes = Buffer.alloc(0)
    if (checksum) {
      const value = crc16(Buffer.concat([Buffer.from([seq, body.length]), body]))
      checksumBytes = Buffer.from([value & 0xff, (value >>> 8) & 0xff])
    }
    const wire = encrypted ? aesCfb(this.key, seq, body, true) : body
    return Buffer.concat([Buffer.from([typeSubtype(type, subtype), frameCtrl, seq, body.length]), wire, checksumBytes])
  }

  /**
   * Largest payload per frame: one GATT size budget minus the 4-byte BluFi
   * header, 2-byte optional checksum, and 2-byte fragment total length.
   */
  _fragmentPayloadLimit(encrypted, checksum) {
    return this.maxFrameBytes - 4 - 2 - (checksum ? 2 : 0)
  }

  _fragmented(type, subtype, payload, options, { forceFrag = false } = {}) {
    const limit = this._fragmentPayloadLimit(options.encrypted, options.checksum)
    if (payload.length <= limit && !forceFrag) return [this._plainFrame(type, subtype, payload, options)]
    if (limit < 1) throw new Error('BLE 帧大小不足以承载 BluFi 分片')
    const frames = []
    for (let offset = 0; offset < payload.length;) {
      const chunk = payload.subarray(offset, Math.min(payload.length, offset + limit))
      offset += chunk.length
      const last = offset >= payload.length
      const data = last ? chunk : Buffer.concat([Buffer.from([payload.length & 0xff, (payload.length >>> 8) & 0xff]), chunk])
      const seq = this._nextSequence()
      let body = data
      let checksumBytes = Buffer.alloc(0)
      if (options.checksum) {
        const value = crc16(Buffer.concat([Buffer.from([seq, body.length]), body]))
        checksumBytes = Buffer.from([value & 0xff, (value >>> 8) & 0xff])
      }
      if (options.encrypted) body = aesCfb(this.key, seq, body, true)
      const frameCtrl = frameControl({ ...options, fragment: !last })
      frames.push(Buffer.concat([Buffer.from([typeSubtype(type, subtype), frameCtrl, seq, body.length]), body, checksumBytes]))
    }
    return frames
  }

  /** Return the initial security negotiation frames for writing over GATT. */
  begin() {
    if (this.framesBuilt) throw new Error('BluFi 会话已经开始')
    this.framesBuilt = true
    this.state = 'negotiating'
    const p = Buffer.from(DH_P_HEX, 'hex')
    const g = Buffer.from([2])
    const pub = Buffer.alloc(128)
    this.publicKey.copy(pub, 128 - this.publicKey.length)
    const parts = []
    for (const value of [p, g, pub]) {
      const length = Buffer.alloc(2)
      length.writeUInt16BE(value.length, 0)
      parts.push(length, value)
    }
    const all = Buffer.concat([Buffer.from([1]), ...parts])
    const totalWithoutTag = all.length - 1
    const lengthAnnouncement = Buffer.from([0, (totalWithoutTag >>> 8) & 0xff, totalWithoutTag & 0xff])
    return [
      this._plainFrame(BLUFI_TYPE.DATA, BLUFI_DATA.NEG, lengthAnnouncement, { encrypted: false, checksum: false }),
      ...this._fragmented(BLUFI_TYPE.DATA, BLUFI_DATA.NEG, all, { encrypted: false, checksum: false }, { forceFrag: true }),
    ]
  }

  _control(subtype, payload = Buffer.alloc(0), { encrypted = this.encrypted, checksum = this.checksum, requireAck = false } = {}) {
    return this._plainFrame(BLUFI_TYPE.CTRL, subtype, payload, { encrypted, checksum, requireAck })
  }

  _securedConfigFrames() {
    const setOpMode = this._control(BLUFI_CTRL.SET_OP_MODE, Buffer.from([1]))
    const frames = [
      ...this._fragmented(BLUFI_TYPE.DATA, BLUFI_DATA.WIFI_SSID, this.ssid, { encrypted: true, checksum: true }),
      ...this._fragmented(BLUFI_TYPE.DATA, BLUFI_DATA.WIFI_PASSWORD, this.password, { encrypted: true, checksum: true }),
      this._control(BLUFI_CTRL.CONNECT_WIFI, Buffer.alloc(0), { encrypted: false, checksum: false }),
    ]
    return [setOpMode, ...frames]
  }

  _onNegotiation(keyData) {
    if (this.key) return []
    let shared
    try { shared = this.dh.computeSecret(keyData) } catch { throw new Error('设备 DH 公钥无效') }
    this.key = blufiSessionKey(shared)
    this.state = 'secured'
    // SET_SEC_MODE itself carries checksum but no encryption. The remaining
    // configuration frames use both after the device accepts this mode.
    const setSecurity = this._control(BLUFI_CTRL.SET_SEC_MODE, Buffer.from([0x03]), { encrypted: false, checksum: true })
    this.encrypted = true
    this.checksum = true
    return [setSecurity, ...this._securedConfigFrames()]
  }

  _parseWifiState(data) {
    if (data.length < 3) throw new Error('Wi-Fi 状态响应过短')
    const opMode = data[0]
    const sta = data[1]
    const softApConnections = data[2]
    const parsed = { opMode, sta, softApConnections, status: ['connected', 'failed', 'connecting', 'no-ip'][sta] || 'unknown', ssid: '', rssi: null, reason: null }
    let offset = 3
    while (offset + 2 <= data.length) {
      const type = data[offset]
      const len = data[offset + 1]
      const value = data.subarray(offset + 2, offset + 2 + len)
      offset += 2 + len
      if (value.length !== len) break
      if (type === BLUFI_DATA.WIFI_SSID) parsed.ssid = value.toString('utf8')
      else if (type === 0x16 && len >= 1) parsed.rssi = value.readInt8(0)
      else if (type === 0x15 && len >= 1) parsed.reason = value[0]
    }
    this.wifi = parsed
    if (parsed.status === 'connected' && parsed.ssid) this.ssidText = parsed.ssid
    return parsed
  }

  _parseWifiList(data) {
    const networks = []
    for (let offset = 0; offset + 1 < data.length;) {
      const length = data[offset++]
      if (length < 1 || offset + length > data.length) break
      const rssi = data.readInt8(offset)
      const ssid = data.subarray(offset + 1, offset + length).toString('utf8')
      offset += length
      if (ssid) networks.push({ ssid, rssi })
    }
    this.networks = networks
    return networks
  }

  _handleComplete(type, subtype, data) {
    if (type === BLUFI_TYPE.DATA && subtype === BLUFI_DATA.NEG) return this._onNegotiation(data)
    if (type === BLUFI_TYPE.DATA && subtype === BLUFI_DATA.ERROR) {
      this.lastError = blufiError(data[0])
      this.state = 'error'
      return []
    }
    if (type === BLUFI_TYPE.DATA && subtype === BLUFI_DATA.WIFI_STATE) {
      const wifi = this._parseWifiState(data)
      if (wifi.status === 'connected') this.state = 'connected'
      else if (wifi.status === 'failed') { this.state = 'failed'; this.lastError = `Wi-Fi 连接失败${wifi.reason !== null ? `（原因码 ${wifi.reason}）` : ''}` }
      else if (wifi.status === 'connecting' || wifi.status === 'no-ip') this.state = 'connecting'
      return []
    }
    if (type === BLUFI_TYPE.DATA && subtype === BLUFI_DATA.VERSION) {
      this.version = { major: data[0], minor: data[1] }
      return []
    }
    if (type === BLUFI_TYPE.DATA && subtype === BLUFI_DATA.WIFI_LIST) {
      this._parseWifiList(data)
      return []
    }
    return []
  }

  /**
   * Consume one GATT notification containing a BluFi frame. Returns any
   * frames the caller should write next (usually empty, but security
   * negotiation returns SET_SEC_MODE and the queued Wi-Fi configuration).
   */
  feed(raw) {
    if (!Buffer.isBuffer(raw)) raw = Buffer.from(raw)
    if (raw.length < 4) throw new Error('BluFi 通知帧过短')
    const seq = raw[2]
    if (seq !== this.readSequence) throw new Error(`BluFi 通知序号不连续（期望 ${this.readSequence}，收到 ${seq}）`)
    this.readSequence = (this.readSequence + 1) & 0xff
    const typeValue = raw[0]
    const type = typeValue & 3
    const subtype = typeValue >>> 2
    const frameCtrl = raw[1]
    const encrypted = Boolean(frameCtrl & 1)
    const checksum = Boolean(frameCtrl & 2)
    const fragment = Boolean(frameCtrl & 16)
    const dataLen = raw[3]
    if (raw.length < 4 + dataLen + (checksum ? 2 : 0)) throw new Error('BluFi 通知长度不足')
    let data = Buffer.from(raw.subarray(4, 4 + dataLen))
    if (encrypted) {
      if (!this.key) throw new Error('设备在安全协商前发送了加密帧')
      data = aesCfb(this.key, seq, data, false)
    }
    if (checksum) {
      const expected = crc16(Buffer.concat([Buffer.from([seq, dataLen]), data]))
      const actual = raw[4 + dataLen] | (raw[5 + dataLen] << 8)
      if (expected !== actual) throw new Error('BluFi 校验和不匹配')
    }
    const key = `${type}:${subtype}`
    let payload
    if (fragment) {
      let state = this.fragments.get(key)
      if (!state) {
        state = { chunks: [] }
        this.fragments.set(key, state)
      }
      // Every non-final fragment carries a two-byte total-length prefix.
      state.chunks.push(Buffer.from(data.subarray(2)))
      return []
    }
    const fragmentState = this.fragments.get(key)
    if (fragmentState) {
      this.fragments.delete(key)
      payload = Buffer.concat([...fragmentState.chunks, data])
    } else payload = data
    return this._handleComplete(type, subtype, payload)
  }

  /** Request current Wi-Fi status. Caller writes returned frames. */
  requestStatus() { return this.encrypted ? [this._control(BLUFI_CTRL.GET_WIFI_STATUS)] : [] }
  /** Ask the device for a Wi-Fi scan. The response arrives via feed(). */
  requestWifiScan() { return this.encrypted ? [this._control(BLUFI_CTRL.GET_WIFI_LIST)] : [] }
  /** Ask the badge to leave its current Wi-Fi connection (saved credentials are not erased). */
  disconnectWifi() { return this.encrypted ? [this._control(BLUFI_CTRL.DISCONNECT_WIFI)] : [] }
  /** Request BluFi protocol version. */
  requestVersion() { return [this._control(BLUFI_CTRL.GET_VERSION)] }
}
