const fs = require('bare-fs')
const path = require('bare-path')
const { test } = require('brittle')
const pkg = require('../package.json')
const lock = require('../package-lock.json')

const root = path.resolve(__dirname, '..')

const directRuntime = {
  'compact-encoding': '3.2.0',
  corestore: '7.11.0',
  'hypercore-crypto': '3.7.0',
  protomux: '3.11.0',
  streamx: '2.27.0',
  z32: '1.1.0'
}

const directDevelopment = {
  hyperdht: '6.32.0'
}

const reviewedClosure = {
  'bare-runtime': '1.29.4',
  'pear-runtime': '1.3.1',
  'bare-bluetooth-apple': '0.4.0',
  hyperswarm: '4.17.0',
  corestore: '7.11.0',
  protomux: '3.11.0',
  'compact-encoding': '3.2.0',
  z32: '1.1.0',
  'hypercore-crypto': '3.7.0',
  paparam: '1.10.1',
  brittle: '3.19.1',
  'bare-build': '1.0.2',
  hyperdht: '6.32.0',
  streamx: '2.27.0'
}

test('direct dependencies and lock root use the reviewed exact versions', (t) => {
  const rootPackage = lock.packages['']

  for (const [name, version] of Object.entries(directRuntime)) {
    t.is(pkg.dependencies[name], version, `${name} package dependency`)
    t.is(rootPackage.dependencies[name], version, `${name} lock dependency`)
  }

  for (const [name, version] of Object.entries(directDevelopment)) {
    t.is(pkg.devDependencies[name], version, `${name} package dev dependency`)
    t.is(rootPackage.devDependencies[name], version, `${name} lock dev dependency`)
  }
})

test('installed API-sensitive packages match the reviewed lock closure', (t) => {
  for (const [name, version] of Object.entries(reviewedClosure)) {
    const manifestPath = path.join(root, 'node_modules', name, 'package.json')
    const manifest = JSON.parse(fs.readFileSync(manifestPath, 'utf8'))
    const lockEntry = lock.packages[`node_modules/${name}`]

    t.is(manifest.version, version, `${name} installed version`)
    t.is(lockEntry.version, version, `${name} lock version`)
  }
})
