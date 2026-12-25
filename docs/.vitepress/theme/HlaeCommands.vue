<script setup>
// The commands of the original HLAE for one game, from docs/commands/hlae/<game>.json.
import { computed, onBeforeUnmount, onMounted, ref } from 'vue'

const props = defineProps({ commands: Array })

const labels = { progress: 'In progress', partly: 'Partly available', available: 'Available' }
const all = computed(() =>
  props.commands.map((command) => {
    const done = command.usage.filter((u) => u.available).length
    const status = !done ? 'progress' : done < command.usage.length ? 'partly' : 'available'
    return { ...command, status, text: JSON.stringify(command).toLowerCase() }
  }),
)
const count = (status) => all.value.filter((c) => c.status === status).length

const query = ref('')
const words = computed(() => query.value.toLowerCase().split(/\s+/).filter(Boolean))
const shown = computed(() => all.value.filter((c) => words.value.every((w) => c.text.includes(w))))

// A link such as #mirv_fov opens that command.
const opened = ref(new Set())
const openLinked = () => {
  const name = decodeURIComponent(location.hash.slice(1))
  if (!all.value.some((c) => c.name === name)) return
  opened.value.add(name)
  requestAnimationFrame(() => document.getElementById(name)?.scrollIntoView())
}
const toggle = (name, event) => (event.target.open ? opened.value.add(name) : opened.value.delete(name))
onMounted(() => {
  openLinked()
  addEventListener('hashchange', openLinked)
})
onBeforeUnmount(() => removeEventListener('hashchange', openLinked))
</script>

<template>
  <div class="hlae">
    <ul class="hlae-counts">
      <li v-for="(label, status) in labels" :key="status" v-show="count(status)">
        <span class="status" :class="status">{{ label }}</span> {{ count(status) }}
      </li>
    </ul>
    <input v-model="query" type="search" placeholder="Find a command or an option" aria-label="Find a command or an option" />
    <details v-for="c in shown" :id="c.name" :key="c.name" :open="opened.has(c.name)" @toggle="toggle(c.name, $event)">
      <summary>
        <strong>{{ c.name }}</strong>
        <span class="status" :class="c.status">{{ labels[c.status] }}</span>
        <span class="hlae-summary">{{ c.summary }}</span>
      </summary>
      <CommandUsage :name="c.name" :usage="c.usage" />
    </details>
    <p v-if="!shown.length" role="status">No command matches “{{ query }}”.</p>
  </div>
</template>
