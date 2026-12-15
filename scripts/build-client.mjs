import { readFileSync, writeFileSync } from 'node:fs'
const root = new URL('../', import.meta.url)
const parts = ['locale','style','core','shared','workbench','monitor','file-tools','files','editor','snapshot','hosts']
const read = file => readFileSync(new URL(file, root), 'utf8').replaceAll('\r\n','\n')
const output = parts.map(name => read('src/' + name + '.inc').trimEnd()).join('\n\n') + '\n'
if (process.argv.includes('--check')) {
  if (read('client.js') !== output) throw Error('Run npm run build to update client.js')
} else writeFileSync(new URL('client.js',root),output)
