import { useEffect, useState } from 'react'

export function isNewer(a: string, b: string) {
  const [x, y] = [a, b].map((v) => v.split('.').map(Number))
  const at = [0, 1, 2].find((i) => x[i] !== y[i])
  return at !== undefined && x[at] > y[at]
}

export function useNewerVersion(current: string | undefined, wanted: boolean | undefined) {
  const [newest, setNewest] = useState<string>()
  useEffect(() => {
    if (!wanted) return
    fetch('https://api.github.com/repos/yarikleto/fragfx/releases/latest')
      .then((answer) => (answer.ok ? answer.json() : undefined))
      .then((release) => setNewest(release?.tag_name?.replace(/^v/, '')))
      .catch(() => {})
  }, [wanted])
  return wanted && current && newest && isNewer(newest, current) ? newest : undefined
}
