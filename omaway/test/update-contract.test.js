const { test } = require('brittle')
const pkg = require('../package.json')

const releaseLink = 'pear://5d1ap958is1ga9fgyokezdjgh153qn8fef1cizgykpxhgepqzphy'

test('omaway 0.1.1 follows the hackathon release link', (t) => {
  t.is(pkg.version, '0.1.1')
  t.is(pkg.upgrade, releaseLink)
  t.is(pkg.author, 'zero-point-module')
  t.is(pkg.repository.url, 'https://github.com/zero-point-module/oma')
  t.is(pkg.bugs.url, 'https://github.com/zero-point-module/oma/issues')
})
