<script setup>
// Shows how a command is typed. `usage` is the list at the top of its page in docs/commands/, or in docs/commands/hlae/.
import { withBase } from 'vitepress'

defineProps({ name: String, usage: Array })

// "start <file> [h264|prores]" -> words, values to fill in, and optional values. Brackets inside brackets stay together.
function parse(args = '') {
  const parts = []
  let depth = 0
  let text = ''
  const add = () => {
    if (text) parts.push(text)
    text = ''
  }
  for (const char of args) {
    if ('[(<'.includes(char)) depth++
    if (char === ' ' && !depth) add()
    else text += char
    if ('])>'.includes(char)) depth--
  }
  add()
  return parts.map((part) => {
    const optional = /^\[[^[\]]*\]$/.test(part)
    const inner = optional ? part.slice(1, -1) : part
    const choices = /[()[\]]/.test(inner) ? [inner] : inner.split('|')
    const kind = optional ? 'optional' : /[<([]/.test(inner) ? 'value' : 'word'
    // <file> -> file, but "x<id>" and "<name>=<value>" keep their brackets
    return { kind, choices: choices.map((c) => c.replace(/^<([^<>]*)>$/, '$1')) }
  })
}
</script>

<template>
  <dl class="usage">
    <div v-for="u in usage" :key="u.args">
      <dt>
        <span class="usage-name">{{ name }}</span>
        <template v-for="(part, i) in parse(u.args)" :key="i">
          {{ ' ' }}<span :class="`usage-${part.kind}`" :title="part.kind === 'optional' ? 'Optional' : undefined"
            ><template v-for="(choice, j) in part.choices" :key="choice"><i v-if="j"> or </i>{{ choice }}</template></span>
        </template>
      </dt>
      <dd>
        {{ u.text }}
        <a v-if="u.available" class="usage-available" :href="withBase(`/commands/${u.available.split(' ')[0]}`)">Use {{ u.available }}</a>
      </dd>
    </div>
  </dl>
</template>
