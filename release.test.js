import test from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'

const manifest = JSON.parse(fs.readFileSync(new URL('./package.json', import.meta.url), 'utf8'))
const index = JSON.parse(fs.readFileSync(new URL('./index.json', import.meta.url), 'utf8'))

test('AI Passport release metadata, published index and runtime file list agree', () => {
  assert.equal(index.format, 1)
  assert.equal(index.plugins.length, 1)
  const plugin = index.plugins[0]
  assert.equal(plugin.name, manifest.name)
  assert.deepEqual(Object.keys(plugin.title).sort(), ['en', 'zh'])
  assert.deepEqual(Object.keys(plugin.description).sort(), ['en', 'zh'])
  assert.equal(plugin.versions[0].version, manifest.version)
  assert.equal(plugin.versions[0].source.type, 'git')
  assert.equal(plugin.versions[0].source.url, 'https://github.com/FoldingSpaceIntelligence/ai-passport')
  assert.match(plugin.versions[0].source.commit, /^[0-9a-f]{40}$/)
  assert.deepEqual(plugin.versions[0].engines, manifest.engines)
  assert.equal(plugin.icon, 'https://cdn.jsdelivr.net/gh/FoldingSpaceIntelligence/ai-passport@main/icon.svg')
  for (const file of ['index.js', 'passport.js', 'blufi.js', 'provisioner.js', 'native-ble.js', 'native', 'ble-provisioner.html', 'ble-provisioner.js', 'updater.js', 'client.js', 'cordis.patch.yml', 'icon.svg', 'LICENSE']) {
    assert.equal(manifest.files.includes(file), true, `manifest files includes ${file}`)
    assert.equal(fs.existsSync(new URL(`./${file}`, import.meta.url)), true, `${file} exists`)
  }
  assert.equal(manifest.files.includes('locale/*.json'), true)
  for (const file of ['locale/zh.json', 'locale/en.json']) assert.equal(fs.existsSync(new URL(`./${file}`, import.meta.url)), true, `${file} exists`)
  assert.equal(manifest.dsh.client.platform, 'web')
  assert.equal(manifest.exports['./client'], './client.js')
  assert.equal(manifest.exports['./icon'], './icon.svg')
  const zh = JSON.parse(fs.readFileSync(new URL('./locale/zh.json', import.meta.url), 'utf8'))
  const en = JSON.parse(fs.readFileSync(new URL('./locale/en.json', import.meta.url), 'utf8'))
  assert.equal(zh.meta.title, 'AI Passport')
  assert.equal(en.meta.title, 'AI Passport')
  assert.ok(zh.meta.description.length > 20 && en.meta.description.length > 20)
})
