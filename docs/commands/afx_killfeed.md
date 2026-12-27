---
title: afx_killfeed
description: "Hide, change, mark or make up kills in the CS:GO kill feed on macOS. The FragFX counterpart of HLAE's (advancedfx) mirv_deathmsg."
summary: "Choose, change and make up kills in the kill feed"
usage:
  - args: "player <player>"
    text: "Show only the kills of this player"
  - args: "all"
    text: "Show everybody's kills (default)"
  - args: "keep on|off"
    text: "Keep kills on the screen, or let them disappear as usual (default)"
  - args: "mark <player>|none"
    text: "Give the kills of this player a red frame, next to everybody else's"
  - args: "seconds <number>|default"
    text: "How long kills stay on the screen"
  - args: "own-seconds <number>|default"
    text: "How long kills with a red frame stay"
  - args: "rule add <option>=<value> ..."
    text: "Hide or change the kills that fit"
  - args: "rule edit <number> <option>=<value> ..."
    text: "Change options of a rule. -<option> takes one out"
  - args: "rule move <number> <number>"
    text: "Move a rule to another place in the list"
  - args: "rule remove <number>"
    text: "Remove a rule"
  - args: "rule list"
    text: "Show all rules with their numbers"
  - args: "rule clear"
    text: "Remove all rules"
  - args: "fake <option>=<value> ..."
    text: "Show a kill that did not happen"
  - args: "players"
    text: "Show who is in the match, with the ways to name them"
  - args: "numbers on|only|off"
    text: "Show the numbers of the players in the kill feed: with the names, instead of them, or not at all (default)"
  - args: "debug on|off"
    text: "Print every kill in the console"
  - args: ""
    text: "Show the current choice"
---

# afx_killfeed

Chooses which kills the kill feed shows and what they look like, on the screen and in recordings. The kill feed is the list of kills in the top right corner.

In [the app](/desktop/guide#kill-feed-and-sounds) you can do all of this with the mouse: Studio shows the last kills, and you choose **Hide kills like this** or **Change**.

<CommandUsage :name="$frontmatter.title" :usage="$frontmatter.usage" />

## Name a player

Wherever a command asks for a player, you can write one of these:

| You write | Who it is |
| --- | --- |
| `76561198000000000` | The player with this SteamID64, a long number that starts with 7656 |
| `#3` | The player with this number in the match. Bots have one too |
| `key:7` | The player whose view you get with this number key while you watch the demo |
| `watched` | The player whose view you see now |

`afx_killfeed players` shows everybody with all of these.

In a [rule](#rules), numbers, keys and `watched` are looked up again for each kill, so `watched` follows you when you watch somebody else. `player` and `mark` keep the player that you meant when you typed the command. They do not work with bots; use a rule for them.

## Only one player

```
afx_killfeed player key:7
```

From now on, only the kills of this player appear. They have the red frame that the game gives to your own kills.

If you want to see everybody's kills, but with a red frame for one player, use `afx_killfeed mark key:7`. As in a match of your own, this player's deaths and assists stand out too.

## How long kills stay

With `afx_killfeed keep on`, every new kill stays, so at the end of a clip you see all of them. The list has 15 lines; after that, the oldest kill makes room for the new one. `afx_killfeed keep off` removes the old ones. When you jump to another place in the demo or a new round starts, the list starts empty.

You can also choose the seconds, from 0.1 to 3600. Here usual kills stay for 3 seconds, and those with a red frame for 10:

```
afx_killfeed seconds 3
afx_killfeed own-seconds 10
```

The seconds are those of the match. In a video that is five times slower, 3 seconds take 15.

## Rules

A rule says which kills it is for, and what happens to them. This one hides all kills with a knife:

```
afx_killfeed rule add weapon=knife* show=no
```

This one shows another name, but only for the headshots of one player:

```
afx_killfeed rule add killer=key:7 headshot=yes killer-name="The One"
```

Put quotes around a text with spaces. The name changes only in the kill feed, not on the scoreboard or anywhere else.

**For each kill, the first rule that fits is used, and the others are not.** Add `continue=yes` to a rule if the rules after it should have a look too. They still look at the real kill, not at the changed one. `rule list` shows the order, and `rule move 3 1` moves the third rule to the top.

### For which kills

All of them must fit. Without any, the rule is for every kill.

| Option | Fits when |
| --- | --- |
| `killer`, `victim`, `helper` | It is this [player](#name-a-player). `none` is nobody and `*` is anybody |
| `weapon` | The weapon has this name, such as `ak47`. `*` stands for any text: `knife*` |
| `headshot`, `wall`, `noscope` | `yes` or `no`: a headshot, through a wall, without the scope |
| `smoke`, `blind`, `flash` | Through smoke, by a killer who was flashed, with the helper's flashbang |
| `dominated`, `revenge`, `wipe` | The icons for a domination, a revenge and a squad wipe |

An exclamation mark in front of a player or a weapon means "not": `killer=!key:7` fits everybody else.

### What happens to them

| Option | What it does |
| --- | --- |
| `show` | `no` hides the kill |
| `killer-name`, `victim-name`, `helper-name` | Another name, up to 100 letters, or about 50 in alphabets such as Cyrillic |
| `set-killer`, `set-victim`, `set-helper` | Another player, with their name and color. `set-helper=none` removes the helper |
| `set-weapon` | The icon of another weapon |
| `set-headshot`, `set-wall`, `set-noscope`, `set-smoke`, `set-blind`, `set-flash`, `set-dominated`, `set-revenge`, `set-wipe` | `yes` shows this icon, `no` hides it. In modes with dominations, such as Arms Race, the game may still show that one |
| `mark-killer`, `mark-victim`, `mark-helper` | `yes` gives the kill a red frame, or a red background for the victim. `no` takes it away |
| `seconds` | How long this kill stays |
| `continue` | `yes`: the next rules have a look too |

::: tip Which name has a weapon?
Type `afx_killfeed debug on` and play the demo. The console shows every kill with its players, its weapon and its icons, and the rule that was used.
:::

## Make up a kill

```
afx_killfeed fake killer=key:7 victim=key:2 weapon=awp noscope=yes
```

The kill appears at once, at any place in the demo. It needs a `victim` and a `weapon`. The other options are `killer`, `helper`, all icons from the first table, and from the second table the names, the red frames and `seconds`. Rules do not change made-up kills.

## Good to know

- To see only the kill feed and nothing else, use [`afx_hud killfeed`](/commands/afx_hud). With `afx_hud none` there is no kill feed at all.
- In a [job file](/guides/render-jobs#change-the-kill-feed), every clip has its own choice, rules and made-up kills.
- Everything lasts until you change it or close the game.
- These commands need one version of the game. If CS:GO has been updated and a command does not work, it says so.
