import { useEffect, useState } from 'react'

/** Whether version a, such as "0.10.0", is newer than b. */
export function isNewer(a: string, b: string) {
  const [x, y] = [a, b].map((v) => v.split('.').map(Number))
  const at = [0, 1, 2].find((i) => x[i] !== y[i])
  return at !== undefined && x[at] > y[at]
}

/** The version of a newer release, if there is one and the user wants to know. */
export function useNewerVersion(current: string | undefined, wanted: boolean | undefined) {
  const [newest, setNewest] = useState<string>()
  useEffect(() => {
    if (!wanted) return
    fetch('https://api.github.com/repos/yarikleto/fragfx/releases/latest')
      .then((answer) => (answer.ok ? answer.json() : undefined))
      .then((release) => setNewest(release?.tag_name?.replace(/^v/, '')))
      .catch(() => {}) // no network is not a problem
  }, [wanted])
  return wanted && current && newest && isNewer(newest, current) ? newest : undefined
}
