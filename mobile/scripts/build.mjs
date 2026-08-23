import { cp, mkdir, rm } from 'node:fs/promises'
import { dirname, resolve } from 'node:path'
import { fileURLToPath } from 'node:url'

import { build } from 'esbuild'

const root = resolve(dirname(fileURLToPath(import.meta.url)), '..')
const dist = resolve(root, 'dist')
const handoffAssets = resolve(root, '../design_handoff_oma_screens/assets')

await rm(dist, { recursive: true, force: true })
await mkdir(resolve(dist, 'assets'), { recursive: true })

await build({
  entryPoints: [resolve(root, 'src/main.js')],
  outfile: resolve(dist, 'app.js'),
  bundle: true,
  format: 'iife',
  platform: 'browser',
  target: ['es2020'],
  minify: true,
  legalComments: 'none',
  define: { global: 'globalThis' }
})

await Promise.all([
  cp(resolve(root, 'index.html'), resolve(dist, 'index.html')),
  cp(resolve(root, 'src/app.css'), resolve(dist, 'app.css')),
  cp(resolve(handoffAssets, 'merle.png'), resolve(dist, 'assets/merle.png')),
  cp(resolve(handoffAssets, 'tex.png'), resolve(dist, 'assets/tex.png'))
])

console.log(`Built Oma mobile demo in ${dist}`)
