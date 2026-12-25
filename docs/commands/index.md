---
description: "All FragFX console commands for recording CS:GO demos, camera paths, free camera and HUD."
outline: false
---

<script setup>
import { data as commands } from './commands.data.js'
import { withBase } from 'vitepress'
</script>

# Commands

Type these in the game's console after starting CS:GO with [`fragfx launch`](/guides/installation#start-the-game).

<p class="usage-key"><span class="usage-word">word</span> type it as it is <span class="usage-value">value</span> replace it with your own <span class="usage-optional">value</span> optional</p>

<section v-for="c in commands" :key="c.name" class="command">
  <h2 :id="c.name"><a :href="withBase(`/commands/${c.name}`)">{{ c.name }}</a> <Badge v-if="c.experimental" type="warning" text="experimental" /></h2>
  <p>{{ c.summary }}</p>
  <CommandUsage :name="c.name" :usage="c.usage" />
</section>

To render clips without the console, see [Rendering Clips from a Job File](/guides/render-jobs).

## Commands from HLAE

We are bringing the commands of the original HLAE to FragFX step by step. These lists show all of them with their options, and what is already available:

- [CS:GO](/commands/hlae/csgo)
- [Counter-Strike 2](/commands/hlae/cs2)
- [CS 1.6 and other GoldSrc games](/commands/hlae/goldsrc)
