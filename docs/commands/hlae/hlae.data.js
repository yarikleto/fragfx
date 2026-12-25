import { readHlaeCommands } from '../../.vitepress/source.mjs'

export default {
  watch: ['./*.json'],
  load: readHlaeCommands,
}
