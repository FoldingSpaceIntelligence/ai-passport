import test from 'node:test'
import assert from 'node:assert/strict'
import crypto from 'node:crypto'
import {
  BLUFI_CTRL, BLUFI_DATA, BLUFI_TYPE, BlufiV1Session, aesCfb, blufiSessionKey, crc16, stripLeadingZeros,
} from './blufi.js'

test('BluFi CRC-16/CCITT and AES-CFB match known vectors', () => {
  assert.equal(crc16(Buffer.from('123456789')), 0xd64e, 'matches Espressif Java BlufiCRC.calcCRC output')
  const key = Buffer.from('000102030405060708090a0b0c0d0e0f', 'hex')
  const iv = Buffer.alloc(16)
  iv[0] = 7
  const plain = Buffer.from('WiFi password is private', 'utf8')
  const cipher = crypto.createCipheriv('aes-128-cfb', key, iv)
  cipher.setAutoPadding(false)
  const expected = Buffer.concat([cipher.update(plain), cipher.final()])
  assert.deepEqual(aesCfb(key, 7, plain, true), expected)
  assert.deepEqual(aesCfb(key, 7, expected, false), plain)
  assert.deepEqual(blufiSessionKey(Buffer.from([0, 0, 1, 2, 3, 4])), crypto.createHash('md5').update(Buffer.from([1, 2, 3, 4])).digest())
  assert.deepEqual(stripLeadingZeros(Buffer.from([0, 0, 9])), Buffer.from([9]))
})

function parseClientFrame(raw, key) {
  const typeValue = raw[0]
  const type = typeValue & 3
  const subtype = typeValue >>> 2
  const ctrl = raw[1]
  const seq = raw[2]
  const len = raw[3]
  const encrypted = Boolean(ctrl & 1)
  const checksum = Boolean(ctrl & 2)
  let data = Buffer.from(raw.subarray(4, 4 + len))
  if (encrypted) data = aesCfb(key, seq, data, false)
  if (checksum) {
    const expected = crc16(Buffer.concat([Buffer.from([seq, len]), data]))
    assert.equal(raw.readUInt16LE(4 + len), expected)
  }
  return { type, subtype, ctrl, seq, data, fragment: Boolean(ctrl & 16) }
}

function deviceFrames(type, subtype, payload, startSequence, { maxData = 128 } = {}) {
  const frames = []
  let seq = startSequence
  const parts = []
  for (let offset = 0; offset < payload.length;) {
    const last = offset + maxData >= payload.length
    parts.push({ chunk: payload.subarray(offset, Math.min(payload.length, offset + maxData)), last })
    offset += maxData
  }
  if (parts.length === 0) parts.push({ chunk: Buffer.alloc(0), last: true })
  for (const part of parts) {
    const data = part.last ? part.chunk : Buffer.concat([Buffer.from([payload.length & 0xff, payload.length >>> 8]), part.chunk])
    const ctrl = part.last ? 0 : 16
    frames.push(Buffer.concat([Buffer.from([((subtype << 2) | type) & 0xff, ctrl, seq & 0xff, data.length]), data]))
    seq++
  }
  return { frames, nextSequence: seq }
}

function encryptedDeviceFrame(type, subtype, data, sequence, key) {
  const seq = sequence & 0xff
  const ctrl = 0b11
  const crc = crc16(Buffer.concat([Buffer.from([seq, data.length]), data]))
  const wire = aesCfb(key, seq, data, true)
  return Buffer.concat([Buffer.from([((subtype << 2) | type) & 0xff, ctrl, seq, data.length]), wire, Buffer.from([crc & 0xff, crc >>> 8])])
}

test('BluFi v1 session negotiates DH-1024, derives the real key, sends encrypted Wi-Fi credentials and parses status', () => {
  const badge = new BlufiV1Session({ ssid: 'Office-2.4G', password: 'correct horse battery staple' })
  const produced = badge.begin()
  assert.ok(produced.length > 2)
  assert.equal(produced[0][0], (BLUFI_DATA.NEG << 2) | BLUFI_TYPE.DATA)
  const announcement = parseClientFrame(produced[0], Buffer.alloc(16))
  assert.deepEqual([...announcement.data], [0, 1, 7])
  let p = Buffer.alloc(0)
  let g = Buffer.alloc(0)
  let clientPublic = Buffer.alloc(0)
  let all = Buffer.alloc(0)
  for (const raw of produced.slice(1)) {
    const frame = parseClientFrame(raw, Buffer.alloc(16))
    assert.equal(frame.type, BLUFI_TYPE.DATA)
    assert.equal(frame.subtype, BLUFI_DATA.NEG)
    all = Buffer.concat([all, frame.fragment ? frame.data.subarray(2) : frame.data])
  }
  assert.equal(all[0], 1)
  let offset = 1
  for (const target of [0, 1, 2]) {
    const length = all.readUInt16BE(offset); offset += 2
    const value = all.subarray(offset, offset + length); offset += length
    if (target === 0) p = value
    if (target === 1) g = value
    if (target === 2) clientPublic = value
  }
  assert.equal(offset, all.length)
  assert.equal(p.length, 128)
  assert.deepEqual(g, Buffer.from([2]))
  assert.equal(clientPublic.length, 128)
  const deviceDH = crypto.createDiffieHellman(p, 2)
  deviceDH.generateKeys()
  const shared = deviceDH.computeSecret(clientPublic)
  const key = blufiSessionKey(shared)
  assert.deepEqual(key, blufiSessionKey(badge.dh.computeSecret(deviceDH.getPublicKey())))
  const devicePub = Buffer.alloc(128)
  deviceDH.getPublicKey().copy(devicePub, 128 - deviceDH.getPublicKey().length)
  const reply = deviceFrames(BLUFI_TYPE.DATA, BLUFI_DATA.NEG, devicePub, 0)
  let outgoing = []
  for (const frame of reply.frames) outgoing = badge.feed(frame)
  assert.equal(badge.state, 'secured')
  assert.ok(outgoing.length >= 5)
  const setSecurity = parseClientFrame(outgoing[0], key)
  assert.equal(setSecurity.type, BLUFI_TYPE.CTRL)
  assert.equal(setSecurity.subtype, BLUFI_CTRL.SET_SEC_MODE)
  assert.equal(setSecurity.ctrl & 1, 0, 'SET_SEC_MODE itself is not encrypted')
  assert.equal(setSecurity.ctrl & 2, 2, 'SET_SEC_MODE carries a checksum')
  assert.deepEqual([...setSecurity.data], [3])

  const decoded = outgoing.slice(1).map(frame => parseClientFrame(frame, key))
  const opMode = decoded.find(frame => frame.type === BLUFI_TYPE.CTRL && frame.subtype === BLUFI_CTRL.SET_OP_MODE)
  assert.equal(Boolean(opMode.ctrl & 1), true)
  assert.deepEqual([...opMode.data], [1])
  const reassemble = (type, subtype) => Buffer.concat(decoded
    .filter(frame => frame.type === type && frame.subtype === subtype)
    .map(frame => frame.fragment ? frame.data.subarray(2) : frame.data))
  assert.equal(reassemble(BLUFI_TYPE.DATA, BLUFI_DATA.WIFI_SSID).toString('utf8'), 'Office-2.4G')
  assert.equal(reassemble(BLUFI_TYPE.DATA, BLUFI_DATA.WIFI_PASSWORD).toString('utf8'), 'correct horse battery staple')
  const connect = decoded.find(frame => frame.type === BLUFI_TYPE.CTRL && frame.subtype === BLUFI_CTRL.CONNECT_WIFI)
  assert.equal(connect.ctrl & 1, 0)
  assert.equal(connect.data.length, 0)
  const plaintextWire = JSON.stringify(outgoing.map(frame => [...frame]))
  assert.equal(plaintextWire.includes('Office-2.4G'), false, 'SSID does not appear in plaintext on the encrypted frames')

  let seq = reply.nextSequence
  const statusData = Buffer.concat([Buffer.from([1, 0, 0, BLUFI_DATA.WIFI_SSID, 6]), Buffer.from('Office', 'utf8'), Buffer.from([0x16, 1, 0xc4])])
  const stateFrame = encryptedDeviceFrame(BLUFI_TYPE.DATA, BLUFI_DATA.WIFI_STATE, statusData, seq++, key)
  outgoing = badge.feed(stateFrame)
  assert.deepEqual(outgoing, [])
  assert.equal(badge.state, 'connected')
  assert.equal(badge.wifi.ssid, 'Office')
  assert.equal(badge.wifi.rssi, -60)
  assert.equal(badge.wifi.status, 'connected')

  const listData = Buffer.concat([Buffer.from([5]), Buffer.from([0xd0]), Buffer.from('WiFi', 'utf8'), Buffer.from([4]), Buffer.from([0xb0]), Buffer.from('Lab', 'utf8')])
  badge.feed(encryptedDeviceFrame(BLUFI_TYPE.DATA, BLUFI_DATA.WIFI_LIST, listData, seq++, key))
  assert.deepEqual(badge.networks, [{ ssid: 'WiFi', rssi: -48 }, { ssid: 'Lab', rssi: -80 }])
  assert.equal(badge.requestStatus().length, 1)
  assert.equal(badge.requestWifiScan().length, 1)
})

test('BluFi rejects out-of-order notifications and unsafe credential lengths', () => {
  const badge = new BlufiV1Session({ ssid: 'Test', password: 'secret' })
  badge.begin()
  assert.throws(() => badge.feed(Buffer.from([0x01, 0, 7, 0])), /序号不连续/)
  assert.throws(() => new BlufiV1Session({ ssid: 'x'.repeat(33), password: '' }), /SSID/)
  assert.throws(() => new BlufiV1Session({ ssid: 'ok', password: 'x'.repeat(65) }), /密码/)
})
